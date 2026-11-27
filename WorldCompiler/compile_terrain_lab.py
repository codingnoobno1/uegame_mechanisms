"""Offline coupled compiler for the isolated Tricity_TerrainLab (`252 x 252 m`).

Usage (from WorldCompiler/.venv):
    python compile_terrain_lab.py
    python compile_terrain_lab.py --stress-hill

Reads ONLY existing raw datasets:
  - WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif
  - WorldData/Raw/mohali_82a_amity/osm_merged.json
  - WorldData/Raw/mohali_82a_amity/overture/buildings.geojson

Writes isolated compiled output into:
  WorldData/Compiled/tricity_terrainlab_82a/
    terrain_manifest.json
    heightmap_u16.r16 / heightmap_u16.png / elevation_grid.f32
    layers/{base_dem,hydro_carve,infra_grading}.r16
    weightmaps/{HealthyGrass..UrbanGround,VegetationExclusionMask}.r8
    waterbody_registry.json + water_meshes/<wb_id>/T_*.json
    roads_v2_3d/T_*.json + lanes_3d.json + roads.json
    buildings_3d.json + landuse.json
    vegetation_registry.json + vegetation_tiles/T_*.json
    landscape_material_registry.json
    terrain_override_registry.json
    lab_summary.json

NEVER modifies `WorldData/Compiled/mohali_82a_amity/` or `Tricity_Master`.
"""
import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from tricity import (  # noqa: E402
    generate_buildings,
    generate_landuse,
    generate_roads,
    generate_tiles,
    hydrology_compiler,
    overture,
    road_geometry,
    roads_3d,
    terrain_compiler,
    vegetation_compiler,
)
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import (  # noqa: E402
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    TerrainElevationProvider,
)
from tricity.validate_geodata import GeoData  # noqa: E402

CONFIG = HERE / "config" / "tricity_regions.json"
OVERRIDES = HERE / "config" / "landmark_overrides.json"
DATA = HERE / "WorldData"
DEM_TIF = DATA / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"
MATERIAL_SCHEMA = HERE / "design" / "TerrainSystem" / "schemas" / "landscape_material_registry.schema.json"

REGION_ID = "tricity_terrainlab_82a"
SOURCE_REGION = "mohali_82a_amity"

# Valid UE 5.3.2 Landscape: 253 x 253 vertices = 2 x 2 components of 2x2 sections of 63x63 quads
VERTICES_X = 253
VERTICES_Y = 253
SUBSECTION_QUADS = 63
SECTIONS_PER_COMP = 2
COMPONENTS_X = 2
COMPONENTS_Y = 2
QUAD_SPACING_M = 1.0
HALO_M = 128.0
TILE_SIZE_M = 128

# Verified lab site centered at (-250, 500) m in Sector 82A (min dist to Amity = 394 m)
X_MIN = -376.0
Y_MIN = 374.0
X_MAX = X_MIN + (VERTICES_X - 1) * QUAD_SPACING_M   # -124.0
Y_MAX = Y_MIN + (VERTICES_Y - 1) * QUAD_SPACING_M   #  626.0


def _make_overrides(frame, path):
    cfg = json.loads(Path(path).read_text(encoding="utf-8")) if Path(path).exists() else {}
    preds = []
    for z in cfg.get("exclusion_zones", []):
        if "buildings" not in z.get("suppress", []):
            continue
        zx, zy, _ = frame.to_local(z["center"]["lon"], z["center"]["lat"])
        r = z["radius_m"]
        info = {"zone": z["id"], "reason": z["reason"]}
        preds.append((lambda fid, c, zx=zx, zy=zy, r=r: math.hypot(c[0] - zx, c[1] - zy) <= r, info))
    return preds


def _default_override_registry(stress_hill=False):
    return {
        "schema": "tricity-terrain-override-registry-v1",
        "version": "1.0.0",
        "overrides": [
            {
                "id": "amity_campus_plateau",
                "region_id": "mohali_82a_amity",
                "enabled": True,
                "priority": 90,
                "operation": "flatten_plateau",
                "shape": {"type": "circle_local_m", "center_local_m": [0.0, 0.0], "radius_m": 230.0},
                "target_z_local_m": 0.0,
                "delta_z_m": None,
                "forced_material_layer": "UrbanGround",
                "blend_width_m": 25.0,
                "blend_curve": "cosine",
                "suppress_layers": ["buildings", "vegetation"],
                "reason": "Protects existing hand-built Amity Horror campus Level Instance at Z=0.0m.",
                "provenance": "HERO_DESIGN",
            },
            {
                "id": "terrainlab_nw_slope_stress",
                "region_id": REGION_ID,
                "enabled": bool(stress_hill),
                "priority": 50,
                "operation": "height_delta",
                "shape": {"type": "circle_local_m", "center_local_m": [-170.0, 575.0], "radius_m": 26.0},
                "target_z_local_m": None,
                "delta_z_m": 5.5,
                "forced_material_layer": None,
                "blend_width_m": 20.0,
                "blend_curve": "cosine",
                "suppress_layers": [],
                "reason": "Optional synthetic +5.5m hill stress test inside Tricity_TerrainLab.",
                "provenance": "SYNTHETIC_LAB_TEST",
            },
        ],
    }


def _default_material_registry():
    schema_doc = json.loads(MATERIAL_SCHEMA.read_text(encoding="utf-8"))
    reg = dict(schema_doc["examples"][0])
    # Update rvt_asset_windows to null for non-WP lab material (direct shared-wrap 10-layer blend)
    reg["rvt_asset_windows"] = None
    reg["platform_budgets"]["use_texture_2d_arrays"] = False
    return reg


def compile_terrain_lab(out_root=None, stress_hill=False):
    if not DEM_TIF.exists():
        raise FileNotFoundError(f"Missing DEM: {DEM_TIF}. Run extract_dem.py --tile N30_E076 first.")
    raw_osm = DATA / "Raw" / SOURCE_REGION / "osm_merged.json"
    raw_ovt = DATA / "Raw" / SOURCE_REGION / "overture" / "buildings.geojson"
    if not raw_osm.exists():
        raise FileNotFoundError(f"Missing OSM raw data: {raw_osm}")

    frame = WorldFrame.from_config(CONFIG)
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    data = GeoData(raw_osm, frame)

    def keep(p):
        return X_MIN <= p[0] <= X_MAX and Y_MIN <= p[1] <= Y_MAX

    def keep_halo(p):
        return (X_MIN - HALO_M) <= p[0] <= (X_MAX + HALO_M) and (Y_MIN - HALO_M) <= p[1] <= (Y_MAX + HALO_M)

    # 1. Extract real OSM + Overture buildings, roads, landuse inside lab (and halo for DSM filtering)
    ov = _make_overrides(frame, OVERRIDES)
    buildings_halo = generate_buildings.generate(data, keep_halo, ov)
    if raw_ovt.exists():
        added_h, _ = overture.merge(overture.load(raw_ovt, frame), frame, keep_halo, ov, buildings_halo)
        buildings_halo = sorted(buildings_halo + added_h, key=lambda b: b["id"])
    buildings = [b for b in buildings_halo if keep(b["centroid"])]

    roads, segments, intersections = generate_roads.generate(data, keep, cfg.get("driving_side", "left"))
    landuse_halo, _ = generate_landuse.generate(data, keep_halo)
    landuse, rivers_legacy = generate_landuse.generate(data, keep)

    conflicts = road_geometry.carriageway_conflicts(buildings, roads)
    for b in buildings:
        b["road_conflict"] = conflicts.get(b["id"])

    # 2. Pass 1A — Base Bare-Earth DEM from verified Copernicus GLO-30
    local_halo, n_rep, halo_x_min, halo_y_max, halo_px, dem_sources = terrain_compiler.reproject_dem_from_geotiff(
        [DEM_TIF], frame, X_MIN, Y_MAX, VERTICES_X, VERTICES_Y,
        spacing_m=QUAD_SPACING_M, halo_m=HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    bare_halo = terrain_compiler.suppress_dsm_surface_artifacts(
        local_halo, buildings=buildings_halo, landuse=landuse_halo,
        x_min=halo_x_min, y_max=halo_y_max, spacing_m=QUAD_SPACING_M, smooth_sigma_m=4.0,
    )
    base_dem = bare_halo[halo_px:halo_px + VERTICES_Y, halo_px:halo_px + VERTICES_X].copy()

    # Optional pre-grading overrides (e.g., stress hill if explicitly enabled)
    ov_reg = _default_override_registry(stress_hill=stress_hill)
    for ov_item in sorted(ov_reg["overrides"], key=lambda o: o["priority"]):
        if not ov_item["enabled"] or ov_item["region_id"] not in (REGION_ID, "*"):
            continue
        if ov_item["operation"] == "height_delta":
            base_dem, _ = terrain_compiler._apply_override(base_dem, ov_item, X_MIN, Y_MAX, QUAD_SPACING_M)

    provider_base = TerrainElevationProvider.from_numpy(
        base_dem, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # 3. Pass 1B — HydrologyCompiler (carve river channel + detect bridge crossings + tiled water mesh)
    hydro = hydrology_compiler.compile_hydrology(
        REGION_ID, data, roads, base_dem, X_MIN, Y_MAX, QUAD_SPACING_M,
        TILE_SIZE_M, keep, provider_base,
    )
    dem_after_hydro = (base_dem + hydro["carve_delta"]).astype(np.float32)
    provider_hydro = TerrainElevationProvider.from_numpy(
        dem_after_hydro, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # 4. Pass 1C — Roads V2 3D Profile & Bridge Solver
    solved_roads = roads_3d.solve_road_profiles(
        roads, provider_base, provider_hydro, keep,
        crossings_internal=hydro["crossings_internal"],
    )

    # 5. Pass 2A — Coupled Building Pads + Road Corridor Grading (skipping bridge spans!)
    dem_after_bld, buildings_3d, bld_pad_mask = terrain_compiler.grade_building_foundations(
        dem_after_hydro, buildings, X_MIN, Y_MAX, QUAD_SPACING_M,
    )
    dem_after_infra, road_surf_mask, road_shoulder_mask = terrain_compiler.grade_road_corridors(
        dem_after_bld, solved_roads["corridors"], solved_roads["junction_disks"],
        solved_roads["bridge_spans"], X_MIN, Y_MAX, QUAD_SPACING_M,
    )
    infra_grading_delta = (dem_after_infra - dem_after_hydro).astype(np.float32)

    # Apply any post-grading plateau overrides for this region
    final_dem = dem_after_infra.copy()
    forced_layers = []
    for ov_item in sorted(ov_reg["overrides"], key=lambda o: o["priority"]):
        if not ov_item["enabled"] or ov_item["region_id"] not in (REGION_ID, "*"):
            continue
        if ov_item["operation"] == "flatten_plateau":
            final_dem, mask = terrain_compiler._apply_override(final_dem, ov_item, X_MIN, Y_MAX, QUAD_SPACING_M)
            if ov_item.get("forced_material_layer"):
                forced_layers.append((ov_item["forced_material_layer"], mask))
    exclusion_delta = (final_dem - dem_after_infra).astype(np.float32)

    # 6. Generate 10-layer Weightmaps (<= 4 active layers per component & vertex)
    comp_quads = SUBSECTION_QUADS * SECTIONS_PER_COMP
    weightmaps_u8, max_active_v, comp_active_names, max_slope_deg = terrain_compiler.generate_weightmaps(
        final_dem, X_MIN, Y_MAX, QUAD_SPACING_M,
        COMPONENTS_X, COMPONENTS_Y, comp_quads,
        landuse=landuse, hydro=hydro,
        road_shoulder_mask=road_shoulder_mask,
        building_pad_mask=bld_pad_mask,
        forced_layer_masks=forced_layers,
    )

    provider_final = TerrainElevationProvider.from_numpy(
        final_dem, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        weightmaps_u8=weightmaps_u8, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # 7. Pass 2B — Emit final 3D Roads V2 + Bridge Deck/Parapets/Abutments + Retaining Walls + 3D Lanes
    road_tiles_3d, lanes_3d, lane_links_3d, roads_3d_stats = roads_3d.emit_road_meshes_3d(
        roads, solved_roads, provider_final, TILE_SIZE_M, keep,
    )

    # 8. Pass 3 — Deterministic Geographically Driven Vegetation (HISM tile groups, 0 violations)
    veg = vegetation_compiler.compile_vegetation(
        REGION_ID, provider_final, X_MIN, Y_MAX, VERTICES_X, VERTICES_Y,
        QUAD_SPACING_M, TILE_SIZE_M,
        buildings=buildings_3d, roads=roads, landuse=landuse, hydro=hydro,
        amity_center=(0.0, 0.0), amity_radius_m=230.0,
    )

    # 9. Write all outputs deterministically into isolated directory
    out_dir = Path(out_root or (DATA / "Compiled")) / REGION_ID
    out_dir.mkdir(parents=True, exist_ok=True)

    # Relativize dem_sources path cleanly
    for ds in dem_sources:
        p = Path(ds["raw_file"])
        try:
            ds["raw_file"] = str(p.relative_to(HERE)).replace("\\", "/")
        except ValueError:
            pass

    input_checksums = {
        "osm_merged_json": data.source_sha256,
        "dem_tif": dem_sources[0]["raw_sha256"],
    }
    if raw_ovt.exists():
        input_checksums["overture_buildings_geojson"] = hashlib.sha256(raw_ovt.read_bytes()).hexdigest()

    terrain_manifest = terrain_compiler.export_terrain_package(
        out_dir=out_dir,
        region_id=REGION_ID,
        frame=frame,
        bounds_local_m={"x_min": X_MIN, "y_min": Y_MIN, "x_max": X_MAX, "y_max": Y_MAX, "halo_m": HALO_M},
        subsection_quads=SUBSECTION_QUADS,
        sections_per_component=SECTIONS_PER_COMP,
        components_x=COMPONENTS_X,
        components_y=COMPONENTS_Y,
        spacing_m=QUAD_SPACING_M,
        z_scale=DEFAULT_Z_SCALE,
        base_dem=base_dem,
        hydro_carve_delta=hydro["carve_delta"],
        infra_grading_delta=infra_grading_delta,
        exclusion_delta=exclusion_delta,
        final_dem=final_dem,
        weightmaps_u8=weightmaps_u8,
        max_active_layers_per_vertex=max_active_v,
        comp_active_names=comp_active_names,
        max_slope_deg=max_slope_deg,
        nodata_repaired=n_rep,
        dem_sources=dem_sources,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
        origin_elev_provenance="VERIFIED_DEM",
        veg_exclusion_mask_u8=veg["exclusion_mask_u8"],
        input_checksums=input_checksums,
    )

    def _write_json(path, obj):
        Path(path).write_text(json.dumps(obj, indent=2, sort_keys=True, ensure_ascii=False), encoding="utf-8")

    # Waterbody registry + tiled water meshes
    _write_json(out_dir / "waterbody_registry.json", hydro["registry"])
    for wb_id, tile_map in hydro["water_meshes"].items():
        generate_tiles.write_blob_dir(out_dir / "water_meshes" / wb_id, tile_map)

    # 3D Roads + 3D Lanes + Buildings 3D + Landuse
    road_shas = generate_tiles.write_blob_dir(out_dir / "roads_v2_3d", road_tiles_3d)
    _write_json(out_dir / "lanes_3d.json", {
        "driving_side": cfg.get("driving_side", "left"),
        "lanes": lanes_3d,
        "connections": lane_links_3d,
    })
    _write_json(out_dir / "roads.json", {"roads": roads, "segments": segments, "intersections": intersections})
    _write_json(out_dir / "buildings_3d.json", buildings_3d)
    _write_json(out_dir / "landuse.json", {"landuse": landuse, "waterways": rivers_legacy})

    # Vegetation registry + tiled HISM placements
    _write_json(out_dir / "vegetation_registry.json", veg["registry"])
    veg_shas = generate_tiles.write_blob_dir(out_dir / "vegetation_tiles", veg["tiles"])

    # Material & override registries
    _write_json(out_dir / "landscape_material_registry.json", _default_material_registry())
    _write_json(out_dir / "terrain_override_registry.json", ov_reg)

    # Verification checks directly on the compiled outputs
    # 1. Under-asphalt clearance check against quantized Landscape heightmap
    asphalt_clearances = []
    for tile in road_tiles_3d.values():
        m = tile.get("asphalt")
        if not m:
            continue
        ox, oy = m["origin"]
        for t in m["t"]:
            cx = (m["v"][t[0]][0] + m["v"][t[1]][0] + m["v"][t[2]][0]) / 3.0 + ox
            cy = (m["v"][t[0]][1] + m["v"][t[1]][1] + m["v"][t[2]][1]) / 3.0 + oy
            cz = (m["v"][t[0]][2] + m["v"][t[1]][2] + m["v"][t[2]][2]) / 3.0
            zt = provider_final.quantized_height_m(cx, cy)
            asphalt_clearances.append(cz - zt)
    min_asphalt_clearance_m = min(asphalt_clearances) if asphalt_clearances else 0.0

    # 2. Bridge clearance check above water surface
    bridge_clearances = []
    for e in solved_roads["active_edges"]:
        for br in e.get("bridges", []):
            deck_zs = [p[2] for i, p in enumerate(e["pts_xyz"]) if br["s0"] <= e["cum"][i] <= br["s1"]]
            if deck_zs:
                soffit_z = min(deck_zs) - roads_3d.BRIDGE_DECK_THICKNESS_M
                bridge_clearances.append(soffit_z - br["z_water"])
    min_bridge_soffit_clearance_m = min(bridge_clearances) if bridge_clearances else None

    # 3. Vegetation exclusion violation count (must be 0!)
    veg_excl_violations = 0
    excl_b = veg["exclusion_mask_bool"]
    for tdata in veg["tiles"].values():
        for insts in tdata["species"].values():
            for inst in insts:
                col = int(round((inst["x"] - X_MIN) / QUAD_SPACING_M))
                row = int(round((Y_MAX - inst["y"]) / QUAD_SPACING_M))
                if 0 <= row < VERTICES_Y and 0 <= col < VERTICES_X and excl_b[row, col]:
                    veg_excl_violations += 1

    summary = {
        "region_id": REGION_ID,
        "stress_hill_enabled": bool(stress_hill),
        "terrain_content_sha256": terrain_manifest["content_sha256"],
        "terrain_stats": terrain_manifest["stats"],
        "waterbodies": len(hydro["registry"]["waterbodies"]),
        "crossings": len(hydro["registry"]["crossings"]),
        "roads_3d_stats": roads_3d_stats,
        "roads_3d_tile_shas": road_shas,
        "buildings_total": len(buildings_3d),
        "buildings_with_foundation": sum(1 for b in buildings_3d if b.get("foundation")),
        "vegetation_stats": veg["stats"],
        "vegetation_tile_shas": veg_shas,
        "qa_gates": {
            "min_asphalt_clearance_m": round(min_asphalt_clearance_m, 4),
            "min_bridge_soffit_clearance_m": round(min_bridge_soffit_clearance_m, 4) if min_bridge_soffit_clearance_m is not None else None,
            "vegetation_exclusion_violations": veg_excl_violations,
            "max_active_layers_per_vertex": max_active_v,
        },
    }
    _write_json(out_dir / "lab_summary.json", summary)
    return summary, out_dir


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stress-hill", action="store_true", help="Enable optional +5.5m synthetic slope stress override")
    ap.add_argument("--out-root", default=None)
    args = ap.parse_args()
    summary, out_dir = compile_terrain_lab(out_root=args.out_root, stress_hill=args.stress_hill)
    print(f"Compiled {REGION_ID} -> {out_dir}")
    print(json.dumps({
        "terrain_content_sha256": summary["terrain_content_sha256"],
        "terrain_stats": summary["terrain_stats"],
        "waterbodies": summary["waterbodies"],
        "crossings": summary["crossings"],
        "roads_3d_stats": summary["roads_3d_stats"],
        "buildings_with_foundation": summary["buildings_with_foundation"],
        "vegetation_stats": summary["vegetation_stats"],
        "qa_gates": summary["qa_gates"],
    }, indent=2))


if __name__ == "__main__":
    main()

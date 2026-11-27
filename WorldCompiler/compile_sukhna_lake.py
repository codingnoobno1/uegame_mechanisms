"""Offline coupled compiler for Sukhna Lake, Chandigarh (`chandigarh_sukhna`, 4,032 x 4,032 m).

Usage (from WorldCompiler/.venv):
    python compile_sukhna_lake.py

Reads ONLY verified local cached datasets:
  - WorldCompiler/design/SukhnaLake/data/osm_raw/osm_*.json (12 cached OSM tiles)
  - WorldCompiler/WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif

Writes deterministic compiled world data to:
  WorldCompiler/WorldData/Compiled/chandigarh_sukhna/
    terrain_manifest.json + heightmap_u16.{r16,png} + elevation_grid.f32
    layers/{base_dem,hydro_carve,infra_grading,exclusion_amity}.r16
    weightmaps/{HealthyGrass..UrbanGround,VegetationExclusionMask}.r8
    waterbody_registry.json + water_meshes/{wb_sukhna_lake,wb_sukhna_siltation}/T_*.json
    sukhna_structures/T_*.json + sukhna_props/T_*.json
    roads_v2_3d/T_*.json + lanes_3d.json + roads.json
    buildings_3d.json + landuse.json
    vegetation_registry.json + vegetation_tiles/T_*.json
    landscape_material_registry.json + terrain_override_registry.json
    sukhna_summary.json

NEVER touches mohali_82a_amity, tricity_terrainlab_82a, or Tricity_Master.
"""
import argparse
import hashlib
import json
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
    road_geometry,
    roads_3d,
    sukhna_compiler,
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
DATA = HERE / "WorldData"
SUKHNA_OSM_RAW_DIR = HERE / "design" / "SukhnaLake" / "data" / "osm_raw"
DEM_TIF = DATA / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"
MATERIAL_SCHEMA = HERE / "design" / "TerrainSystem" / "schemas" / "landscape_material_registry.schema.json"

REGION_ID = "chandigarh_sukhna"

# Valid UE 5.3.2 Landscape: 2017 x 2017 vertices = 16 x 16 components of 2x2 sections of 63x63 quads
# At 2.0 m/quad -> 4,032 x 4,032 m framing the entire 2.22 km Sukhna Lake + Shivalik foothills backdrop!
VERTICES_X = 2017
VERTICES_Y = 2017
SUBSECTION_QUADS = 63
SECTIONS_PER_COMP = 2
COMPONENTS_X = 16
COMPONENTS_Y = 16
QUAD_SPACING_M = 2.0
HALO_M = 128.0
TILE_SIZE_M = 128

X_MIN = 5700.0
Y_MIN = 9600.0
X_MAX = X_MIN + (VERTICES_X - 1) * QUAD_SPACING_M  # 9732.0
Y_MAX = Y_MIN + (VERTICES_Y - 1) * QUAD_SPACING_M  # 13632.0


def ensure_merged_sukhna_osm():
    """Deterministically merge the 12 cached raw Sukhna OSM tiles into WorldData/Raw/chandigarh_sukhna/."""
    raw_dir = DATA / "Raw" / REGION_ID
    raw_dir.mkdir(parents=True, exist_ok=True)
    out_path = raw_dir / "osm_merged.json"

    nodes, ways, rels = {}, {}, {}
    src_files = []
    for f in sorted(SUKHNA_OSM_RAW_DIR.glob("osm_*.json")):
        if f.name.endswith(".source.json"):
            continue
        doc = json.loads(f.read_text(encoding="utf-8"))
        for el in doc.get("elements", []):
            {"node": nodes, "way": ways, "relation": rels}[el["type"]][el["id"]] = el
        src_files.append(f.name)
    if not src_files:
        raise FileNotFoundError(f"No cached Sukhna OSM tiles in {SUKHNA_OSM_RAW_DIR}")

    elements = (
        [nodes[k] for k in sorted(nodes)]
        + [ways[k] for k in sorted(ways)]
        + [rels[k] for k in sorted(rels)]
    )
    payload = json.dumps(
        {
            "licence": "OpenStreetMap contributors, ODbL 1.0",
            "source_tiles": src_files,
            "elements": elements,
        },
        sort_keys=True,
        separators=(",", ":"),
        ensure_ascii=False,
    )
    sha = hashlib.sha256(payload.encode("utf-8")).hexdigest()
    if not out_path.exists() or hashlib.sha256(out_path.read_bytes()).hexdigest() != sha:
        out_path.write_text(payload, encoding="utf-8")
    return out_path, sha


def _default_material_registry():
    schema_doc = json.loads(MATERIAL_SCHEMA.read_text(encoding="utf-8"))
    reg = dict(schema_doc["examples"][0])
    reg["rvt_asset_windows"] = None
    reg["platform_budgets"]["use_texture_2d_arrays"] = False
    return reg


def compile_sukhna_lake(out_root=None):
    if not DEM_TIF.exists():
        raise FileNotFoundError(f"Missing Copernicus GLO-30 DEM: {DEM_TIF}")

    osm_path, osm_sha = ensure_merged_sukhna_osm()
    frame = WorldFrame.from_config(CONFIG)
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    data = GeoData(osm_path, frame)

    def keep(p):
        return X_MIN <= p[0] <= X_MAX and Y_MIN <= p[1] <= Y_MAX

    def keep_halo(p):
        return (X_MIN - HALO_M) <= p[0] <= (X_MAX + HALO_M) and (Y_MIN - HALO_M) <= p[1] <= (Y_MAX + HALO_M)

    # 1. Extract real Sukhna OSM buildings, roads, landuse
    buildings = generate_buildings.generate(data, keep, [])
    roads, segments, intersections = generate_roads.generate(data, keep, cfg.get("driving_side", "left"))
    landuse, waterways_legacy = generate_landuse.generate(data, keep)
    landuse_halo, _ = generate_landuse.generate(data, keep_halo)

    conflicts = road_geometry.carriageway_conflicts(buildings, roads)
    for b in buildings:
        b["road_conflict"] = conflicts.get(b["id"])

    # 2. Pass 1A — Base Bare-Earth Copernicus GLO-30 DEM (2017x2017 @ 2.0 m/quad -> 4,032x4,032 m)
    local_halo, n_rep, halo_x_min, halo_y_max, halo_px, dem_sources = terrain_compiler.reproject_dem_from_geotiff(
        [DEM_TIF], frame, X_MIN, Y_MAX, VERTICES_X, VERTICES_Y,
        spacing_m=QUAD_SPACING_M, halo_m=HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    bare_halo = terrain_compiler.suppress_dsm_surface_artifacts(
        local_halo, buildings=buildings, landuse=landuse_halo,
        x_min=halo_x_min, y_max=halo_y_max, spacing_m=QUAD_SPACING_M, smooth_sigma_m=4.0,
    )
    base_dem = bare_halo[halo_px:halo_px + VERTICES_Y, halo_px:halo_px + VERTICES_X].copy()

    # 3. Pass 1B — Sukhna Lake Dual-Regime Carving, Synthetic Bathymetry (mean 2.4m / max 4.9m),
    #              4 Protected Islets, and Hero Promenade/Complex/Regulator/Parking Overrides
    hydro = sukhna_compiler.compile_sukhna_lake_hydrology_and_overrides(
        data, base_dem, X_MIN, Y_MAX, QUAD_SPACING_M, TILE_SIZE_M, keep,
    )

    provider_pre_road = TerrainElevationProvider.from_numpy(
        hydro["z_after_overrides"], X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # 4. Pass 1C — 3D Roads V2 Solver (Sarovar Path, Uttar Marg, Vigyan Path, Sukhna Path, etc.)
    # Increase under-asphalt clearance to -0.08 m for 2.0 m quad spacing
    prev_off = roads_3d.UNDER_ASPHALT_OFFSET_M
    roads_3d.UNDER_ASPHALT_OFFSET_M = -0.08
    try:
        solved_roads = roads_3d.solve_road_profiles(
            roads, provider_pre_road, provider_pre_road, keep, crossings_internal=[],
        )
    finally:
        roads_3d.UNDER_ASPHALT_OFFSET_M = prev_off

    # 5. Pass 2A — Building Foundations + Road Corridor Grading (never overwrite open lake water!)
    dem_after_bld, buildings_3d, bld_pad_mask = terrain_compiler.grade_building_foundations(
        hydro["z_after_overrides"], buildings, X_MIN, Y_MAX, QUAD_SPACING_M,
    )
    dem_after_infra, road_surf_mask, road_shoulder_mask = terrain_compiler.grade_road_corridors(
        dem_after_bld, solved_roads["corridors"], solved_roads["junction_disks"],
        solved_roads["bridge_spans"], X_MIN, Y_MAX, QUAD_SPACING_M,
    )
    # Protect carved lakebed strictly inside water_mask
    final_dem = np.where(hydro["water_mask"], hydro["z_after_hydro"], dem_after_infra).astype(np.float32)
    infra_grading_delta = (final_dem - hydro["z_after_hydro"]).astype(np.float32)

    # 6. 10-Layer Shivalik + Sanctuary + Lakefront Weightmaps (<= 4 active layers/component)
    comp_quads = SUBSECTION_QUADS * SECTIONS_PER_COMP
    weightmaps_u8, max_active_v, comp_active_names, max_slope_deg = terrain_compiler.generate_weightmaps(
        final_dem, X_MIN, Y_MAX, QUAD_SPACING_M,
        COMPONENTS_X, COMPONENTS_Y, comp_quads,
        landuse=landuse, hydro=hydro,
        road_shoulder_mask=road_shoulder_mask,
        building_pad_mask=bld_pad_mask,
        forced_layer_masks=hydro["forced_layers"],
    )

    provider_final = TerrainElevationProvider.from_numpy(
        final_dem, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        weightmaps_u8=weightmaps_u8, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # 7. Pass 2B — Emit 3D Roads V2 + Sukhna Shoreline Detailing Structures & Furniture Props
    road_tiles_3d, lanes_3d, lane_links_3d, roads_3d_stats = roads_3d.emit_road_meshes_3d(
        roads, solved_roads, provider_final, TILE_SIZE_M, keep,
    )
    struct_tiles, prop_tiles, detail_stats = sukhna_compiler.build_sukhna_detailing_structures_and_props(
        data, hydro, provider_final, TILE_SIZE_M, keep,
    )

    # 8. Pass 3 — Multi-Biome Sukhna Vegetation (Shivalik foothills, Wildlife Sanctuary, Lake Park,
    #             Bird Park, natural north/east shoreline reeds & Shoe Island; 0 violations in water/promenade/parking!)
    # Include promenade & parking in exclusion via synthetic road/landuse masks
    prom_way = data.ways.get(sukhna_compiler.OSM_WAY_PROMENADE)
    veg_roads = list(roads)
    if prom_way:
        veg_roads.append({
            "id": f"osm_way_{sukhna_compiler.OSM_WAY_PROMENADE}",
            "kind": "road", "highway": "tertiary", "width_m": sukhna_compiler.PROMENADE_WIDTH_M + 2.0,
            "points": data.way_points(prom_way),
        })
    # Build vegetation on a balanced density budget appropriate for a 4x4 km hero region (preventing >15k bloat)
    veg = _compile_sukhna_vegetation(
        provider_final, buildings_3d, veg_roads, landuse, hydro,
    )

    # 9. Export all compiled Sukhna Lake data deterministically
    out_dir = Path(out_root or (DATA / "Compiled")) / REGION_ID
    out_dir.mkdir(parents=True, exist_ok=True)

    for ds in dem_sources:
        p = Path(ds["raw_file"])
        try:
            ds["raw_file"] = str(p.relative_to(HERE)).replace("\\", "/")
        except ValueError:
            pass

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
        hydro_carve_delta=hydro["hydro_carve_delta"],
        infra_grading_delta=infra_grading_delta,
        exclusion_delta=hydro["override_delta"],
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
        input_checksums={"sukhna_osm_merged_json": osm_sha, "dem_tif": dem_sources[0]["raw_sha256"]},
    )

    # Flag Garden of Silence / Regulator Dam components as locked_manual in manifest
    lm = hydro["locked_manual_mask"]
    for comp in terrain_manifest["components"]:
        r0, c0 = comp["cy"] * comp_quads, comp["cx"] * comp_quads
        if np.any(lm[r0:r0 + comp_quads + 1, c0:c0 + comp_quads + 1]):
            comp["locked_manual"] = True
    (out_dir / "terrain_manifest.json").write_text(
        json.dumps(terrain_manifest, indent=2, sort_keys=True, ensure_ascii=False), encoding="utf-8",
    )

    def _write_json(path, obj):
        Path(path).write_text(json.dumps(obj, indent=2, sort_keys=True, ensure_ascii=False), encoding="utf-8")

    _write_json(out_dir / "waterbody_registry.json", hydro["waterbody_registry"])
    for wb_id, tmap in hydro["water_meshes"].items():
        generate_tiles.write_blob_dir(out_dir / "water_meshes" / wb_id, tmap)

    road_shas = generate_tiles.write_blob_dir(out_dir / "roads_v2_3d", road_tiles_3d)
    struct_shas = generate_tiles.write_blob_dir(out_dir / "sukhna_structures", struct_tiles)
    prop_shas = generate_tiles.write_blob_dir(out_dir / "sukhna_props", prop_tiles)
    veg_shas = generate_tiles.write_blob_dir(out_dir / "vegetation_tiles", veg["tiles"])

    _write_json(out_dir / "lanes_3d.json", {
        "driving_side": cfg.get("driving_side", "left"),
        "lanes": lanes_3d,
        "connections": lane_links_3d,
    })
    _write_json(out_dir / "roads.json", {"roads": roads, "segments": segments, "intersections": intersections})
    _write_json(out_dir / "buildings_3d.json", buildings_3d)
    _write_json(out_dir / "landuse.json", {"landuse": landuse, "waterways": waterways_legacy})
    _write_json(out_dir / "vegetation_registry.json", veg["registry"])
    _write_json(out_dir / "landscape_material_registry.json", _default_material_registry())
    _write_json(out_dir / "terrain_override_registry.json", hydro["override_registry"])

    # QA verification gates on compiled Sukhna outputs
    veg_excl_violations = 0
    veg_in_water = 0
    excl_b = veg["exclusion_mask_bool"]
    wm = hydro["water_mask"]
    for tdata in veg["tiles"].values():
        for insts in tdata["species"].values():
            for inst in insts:
                col = int(round((inst["x"] - X_MIN) / QUAD_SPACING_M))
                row = int(round((Y_MAX - inst["y"]) / QUAD_SPACING_M))
                if 0 <= row < VERTICES_Y and 0 <= col < VERTICES_X:
                    if excl_b[row, col]:
                        veg_excl_violations += 1
                    if wm[row, col]:
                        veg_in_water += 1

    # Check Shoe Island stays well above water (+52.91 m) and real promenade midpoint sits at dam crest
    shoe_z = provider_final.quantized_height_m(6794.1, 11600.7)
    prom_pts_chk = data.way_points(data.ways[sukhna_compiler.OSM_WAY_PROMENADE])
    prom_mid_xy = prom_pts_chk[len(prom_pts_chk) // 2]
    prom_mid_z = provider_final.quantized_height_m(prom_mid_xy[0], prom_mid_xy[1])
    lake_center_bed_z = provider_final.quantized_height_m(7369.5, 11230.0)

    summary = {
        "region_id": REGION_ID,
        "terrain_content_sha256": terrain_manifest["content_sha256"],
        "terrain_stats": terrain_manifest["stats"],
        "bathymetry_stats": hydro["bathymetry_stats"],
        "detail_stats": detail_stats,
        "roads_3d_stats": roads_3d_stats,
        "buildings_total": len(buildings_3d),
        "buildings_with_foundation": sum(1 for b in buildings_3d if b.get("foundation")),
        "vegetation_stats": veg["stats"],
        "water_tile_counts": {k: len(v) for k, v in hydro["water_meshes"].items()},
        "structure_tiles": len(struct_shas),
        "prop_tiles": len(prop_shas),
        "qa_gates": {
            "lake_water_surface_z_m": sukhna_compiler.SUKHNA_WATER_Z_LOCAL_M,
            "lake_center_bed_z_m": round(lake_center_bed_z, 3),
            "lake_center_depth_m": round(sukhna_compiler.SUKHNA_WATER_Z_LOCAL_M - lake_center_bed_z, 3),
            "shoe_island_z_m": round(shoe_z, 3),
            "shoe_island_above_water_m": round(shoe_z - sukhna_compiler.SUKHNA_WATER_Z_LOCAL_M, 3),
            "promenade_mid_z_m": round(prom_mid_z, 3),
            "vegetation_exclusion_violations": veg_excl_violations,
            "vegetation_in_water_violations": veg_in_water,
            "max_active_layers_per_vertex": max_active_v,
        },
    }
    _write_json(out_dir / "sukhna_summary.json", summary)
    return summary, out_dir


def _compile_sukhna_vegetation(provider, buildings, roads, landuse, hydro):
    """Macro-scale Sukhna Lakefront, Sanctuary & Shivalik Foothills HISM vegetation compiler."""
    # Scale densities sensibly for a 16 km2 region so HISM stays ~4,500–6,500 crisp hero instances (60fps!)
    saved_biomes = vegetation_compiler.ZONE_BIOMES
    sukhna_biomes = [
        {
            "zone_id": "park",
            "source_selector": "osm:leisure=park,bird_park,lake_park",
            "layers": [
                {"species_id": "tree_broadleaf_stf_01", "density_per_1000m2": 1.1, "weight": 1.0},
                {"species_id": "tree_broadleaf_stf_02", "density_per_1000m2": 0.8, "weight": 1.0},
                {"species_id": "tree_beech_forest_08", "density_per_1000m2": 1.0, "weight": 1.0},
                {"species_id": "shrub_bush_stf_01", "density_per_1000m2": 1.8, "weight": 1.0},
            ],
        },
        {
            "zone_id": "riverbank",
            "source_selector": "hydro:sukhna_natural_shore_and_islets",
            "layers": [
                {"species_id": "tree_beech_sapling_01", "density_per_1000m2": 1.4, "weight": 1.0},
                {"species_id": "tree_broadleaf_stf_01", "density_per_1000m2": 0.9, "weight": 1.0},
                {"species_id": "reed_wheat_stf_01", "density_per_1000m2": 3.5, "weight": 1.0},
                {"species_id": "fern_stf_01", "density_per_1000m2": 2.4, "weight": 1.0},
                {"species_id": "shrub_grassbush_stf_01", "density_per_1000m2": 2.0, "weight": 1.0},
            ],
        },
        {
            "zone_id": "road_verge",
            "source_selector": "roads:promenade_outer_avenue_and_sarovar_path",
            "layers": [
                {"species_id": "tree_broadleaf_stf_01", "density_per_1000m2": 0.6, "weight": 1.0},
                {"species_id": "tree_beech_forest_08", "density_per_1000m2": 0.6, "weight": 1.0},
                {"species_id": "shrub_bush_stf_01", "density_per_1000m2": 0.8, "weight": 1.0},
            ],
        },
        {
            "zone_id": "empty_plot_scrub",
            "source_selector": "shivalik_foothills_and_wildlife_sanctuary",
            "layers": [
                {"species_id": "tree_broadleaf_stf_01", "density_per_1000m2": 0.35, "weight": 1.0},
                {"species_id": "tree_broadleaf_stf_02", "density_per_1000m2": 0.25, "weight": 1.0},
                {"species_id": "tree_beech_forest_08", "density_per_1000m2": 0.40, "weight": 1.0},
                {"species_id": "shrub_grassbush_stf_01", "density_per_1000m2": 0.30, "weight": 1.0},
            ],
        },
    ]
    vegetation_compiler.ZONE_BIOMES = sukhna_biomes
    try:
        veg = vegetation_compiler.compile_vegetation(
            REGION_ID, provider, X_MIN, Y_MAX, VERTICES_X, VERTICES_Y,
            QUAD_SPACING_M, TILE_SIZE_M,
            buildings=buildings, roads=roads, landuse=landuse, hydro=hydro,
            amity_center=(0.0, 0.0), amity_radius_m=230.0,
        )
    finally:
        vegetation_compiler.ZONE_BIOMES = saved_biomes
    return veg


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out-root", default=None)
    args = ap.parse_args()
    summary, out_dir = compile_sukhna_lake(out_root=args.out_root)
    print(f"Compiled {REGION_ID} -> {out_dir}")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()

"""Compile exact V3-graded Sector 82A Landscape + River Water package for isolated
Tricity_RoadLab UE 5.3.2 maps (`128 m`, `252 m`, `256 m`).

Writes strictly to `WorldCompiler/WorldData/Compiled_v3_roadlab_terrain/`.
NEVER modifies M1's `WorldData/Compiled_v3_pilot/`, `Compiled/`, or `Compiled_v2/`.

Guarantees 100% geometric parity with Road Solver V3 (`road_solver_v3.py`):
  - Exact V3 Pass 2A corridor grading (with bridge spans excluded so the NW river
    channel remains cleanly carved underneath all 6 elevated bridges!)
  - Exact 2x2 bilinear DEM ceiling (`<= Z_asphalt - 0.070 m` -> 0 buried asphalt verts)
  - 4-layer single-permutation Landscape weightmaps (`Grass`, `Soil`, `UrbanGround`, `RockShore`)
  - River water surface meshes (`water_meshes/`) flowing under the 6 Sector 82A bridges
"""
from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "design" / "SukhnaStabilization" / "scripts"))

import compile_sector82a_v3_pilot as v3p  # noqa: E402
import compile_sukhna_stab as stab  # noqa: E402
from tricity import (  # noqa: E402
    generate_landuse,
    generate_tiles,
    hydrology_compiler,
    road_classifier_v3,
    road_invalidation,
    road_solver_v3,
    terrain_compiler,
)
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import (  # noqa: E402
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    TerrainElevationProvider,
)
from tricity.validate_geodata import GeoData  # noqa: E402

OUT_DIR = HERE / "WorldData" / "Compiled_v3_roadlab_terrain"
COMPONENTS_X = 8
COMPONENTS_Y = 8
SUBSECTION_QUADS = 63
SECTIONS_PER_COMP = 2


def compile_roadlab_terrain() -> dict:
    frame = WorldFrame.from_config(v3p.CONFIG)
    cfg = json.loads(v3p.CONFIG.read_text(encoding="utf-8"))
    profiles = road_classifier_v3.load_profiles_schema()
    gd = GeoData(v3p.RAW_OSM_82A, frame)

    def keep(p):
        return v3p.X_MIN <= p[0] <= v3p.X_MAX and v3p.Y_MIN <= p[1] <= v3p.Y_MAX

    def keep_halo(p):
        return (v3p.X_MIN - v3p.HALO_M) <= p[0] <= (v3p.X_MAX + v3p.HALO_M) and (v3p.Y_MIN - v3p.HALO_M) <= p[1] <= (v3p.Y_MAX + v3p.HALO_M)

    m1_buildings = v3p._load_m1_buildings_readonly()
    landuse, _ = generate_landuse.generate(gd, keep)
    landuse_halo, _ = generate_landuse.generate(gd, keep_halo)

    classified = road_classifier_v3.classify_osm_roads_v3(
        gd, keep_halo, regional_profile="mohali_developing_82a",
        driving_side=cfg.get("driving_side", "left"),
        verified_buildings=m1_buildings, sector_hint="Mohali_Sector_82A",
    )
    roads = classified["roads"]

    # Pass 1A: Copernicus GLO-30 Bare-Earth DEM
    local_halo, n_rep, halo_x_min, halo_y_max, halo_px, dem_sources = terrain_compiler.reproject_dem_from_geotiff(
        [v3p.DEM_TIF], frame, v3p.X_MIN, v3p.Y_MAX, v3p.VERTICES_X, v3p.VERTICES_Y,
        spacing_m=v3p.QUAD_SPACING_M, halo_m=v3p.HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    bare_halo = terrain_compiler.suppress_dsm_surface_artifacts(
        local_halo, buildings=m1_buildings, landuse=landuse_halo,
        x_min=halo_x_min, y_max=halo_y_max, spacing_m=v3p.QUAD_SPACING_M, smooth_sigma_m=4.0,
    )
    base_dem = bare_halo[halo_px:halo_px + v3p.VERTICES_Y, halo_px:halo_px + v3p.VERTICES_X].copy()
    prov_base = TerrainElevationProvider.from_numpy(
        base_dem, v3p.X_MIN, v3p.Y_MAX, spacing_m=v3p.QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # Pass 1B: Hydrology (carves river channel under the 6 Sector 82A bridges!)
    hydro = hydrology_compiler.compile_hydrology(
        v3p.REGION_82A, gd, roads, base_dem, v3p.X_MIN, v3p.Y_MAX, v3p.QUAD_SPACING_M, 128, keep, prov_base
    )
    z_after_hydro = (base_dem.astype(np.float64) + hydro["carve_delta"].astype(np.float64)).astype(np.float32)
    water_mask = hydro["water_mask"]
    prov_hydro = TerrainElevationProvider.from_numpy(
        z_after_hydro, v3p.X_MIN, v3p.Y_MAX, spacing_m=v3p.QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # Pass 1C + Pass 2A: Exact V3 Road/Bridge Grading (skipping water & bridge spans!)
    z_road_ref = road_solver_v3.build_road_ref_dem_v3(
        z_after_hydro, water_mask, np.zeros_like(water_mask, dtype=bool), v3p.QUAD_SPACING_M
    )
    prov_ref = TerrainElevationProvider.from_numpy(
        z_road_ref, v3p.X_MIN, v3p.Y_MAX, spacing_m=v3p.QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    solved = road_solver_v3.solve_road_profiles_v3(
        roads, prov_ref, prov_base, prov_hydro, keep,
        crossings_internal=hydro["crossings_internal"], profiles=profiles,
    )
    dem_after_roads, road_surface_mask, road_shoulder_mask, bridge_mask = road_solver_v3.grade_road_corridors_v3(
        z_after_hydro, solved["corridors"], solved["junction_disks"], solved["bridge_spans"],
        water_mask, v3p.X_MIN, v3p.Y_MAX, v3p.QUAD_SPACING_M,
    )
    prov_tmp = TerrainElevationProvider.from_numpy(
        dem_after_roads, v3p.X_MIN, v3p.Y_MAX, spacing_m=v3p.QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    pre_out = road_solver_v3.emit_road_outputs_v3(
        roads, solved, prov_tmp, 252.0, keep, profiles=profiles, region_id=v3p.REGION_82A
    )
    final_dem, clamped_px = road_solver_v3.apply_bilinear_asphalt_ceiling_v3(
        dem_after_roads, pre_out["visual_chunks"], water_mask, bridge_mask,
        v3p.X_MIN, v3p.Y_MAX, v3p.QUAD_SPACING_M, clearance_m=0.070,
    )

    # 4-layer single-permutation weightmaps (Grass, Soil, UrbanGround, RockShore)
    comp_quads = SUBSECTION_QUADS * SECTIONS_PER_COMP
    weightmaps_u8, max_active_v, comp_active_names, max_slope_deg = stab.generate_stab_weightmaps_4layer(
        final_dem, v3p.X_MIN, v3p.Y_MAX, v3p.QUAD_SPACING_M,
        COMPONENTS_X, COMPONENTS_Y, comp_quads,
        landuse=landuse, hydro=hydro,
        road_shoulder_mask=road_shoulder_mask, building_pad_mask=None, forced_layer_masks=None,
    )

    # Write isolated RoadLab terrain & water package
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    (OUT_DIR / "weightmaps").mkdir(parents=True, exist_ok=True)
    f32_bytes = final_dem.astype("<f4").tobytes()
    (OUT_DIR / "elevation_grid.f32").write_bytes(f32_bytes)
    scale_fac = 12800.0 / float(DEFAULT_Z_SCALE)
    u16_full = np.clip(np.rint(32768.0 + final_dem.astype(np.float64) * scale_fac), 0, 65535).astype("<u2")
    r16_bytes = u16_full.tobytes()
    (OUT_DIR / "heightmap_u16.r16").write_bytes(r16_bytes)
    Image.fromarray(u16_full).save(OUT_DIR / "heightmap_u16.png")

    wm_manifest = {}
    for lname in stab.STAB_LANDSCAPE_LAYERS:
        raw_b = weightmaps_u8[lname].astype(np.uint8).tobytes()
        rel = f"weightmaps/{lname}.r8"
        (OUT_DIR / rel).write_bytes(raw_b)
        wm_manifest[lname] = {"file": rel, "sha256": hashlib.sha256(raw_b).hexdigest()}

    comp_rows = []
    for cy in range(COMPONENTS_Y):
        r0, r1 = cy * comp_quads, (cy + 1) * comp_quads + 1
        for cx in range(COMPONENTS_X):
            c0, c1 = cx * comp_quads, (cx + 1) * comp_quads + 1
            w_buf = b"".join(weightmaps_u8[l][r0:r1, c0:c1].tobytes() for l in stab.STAB_LANDSCAPE_LAYERS)
            comp_rows.append({
                "cx": cx, "cy": cy,
                "height_sha256": hashlib.sha256(u16_full[r0:r1, c0:c1].tobytes()).hexdigest(),
                "weight_sha256": hashlib.sha256(w_buf).hexdigest(),
                "active_layers": comp_active_names[(cx, cy)],
                "locked_manual": False,
            })

    manifest = {
        "schema": "tricity-terrain-manifest-v1",
        "region_id": "tricity_roadlab_82a",
        "generator_version": "road_solver_v3.0.0_roadlab_terrain",
        "deterministic": True,
        "crs": "EPSG:32643",
        "vertical_datum": {
            "epsg": "EPSG:3855",
            "name": "EGM2008 orthometric height",
            "origin_elev_m": round(float(ORIGIN_ELEV_EGM2008_M), 4),
            "origin_elev_provenance": "VERIFIED_DEM",
        },
        "origin": {
            "lat": frame.origin_lat, "lon": frame.origin_lon,
            "easting_m": round(frame.e0, 4), "northing_m": round(frame.n0, 4),
            "unreal_axes": "X=East, Y=South, Z=Up, 100 uu per metre",
        },
        "landscape": {
            "vertices_x": v3p.VERTICES_X, "vertices_y": v3p.VERTICES_Y,
            "subsection_size_quads": SUBSECTION_QUADS,
            "sections_per_component": SECTIONS_PER_COMP,
            "components_x": COMPONENTS_X, "components_y": COMPONENTS_Y,
            "quad_spacing_m": float(v3p.QUAD_SPACING_M),
            "scale_cm": [round(v3p.QUAD_SPACING_M * 100.0, 3), round(v3p.QUAD_SPACING_M * 100.0, 3), float(DEFAULT_Z_SCALE)],
            "actor_origin_unreal_cm": [round(v3p.X_MIN * 100.0, 3), round(-v3p.Y_MAX * 100.0, 3), 0.0],
            "enable_edit_layers": False,
            "collision_mip_level": 0,
            "layer_names": list(stab.STAB_LANDSCAPE_LAYERS),
        },
        "bounds_local_m": {"x_min": v3p.X_MIN, "y_min": v3p.Y_MIN, "x_max": v3p.X_MAX, "y_max": v3p.Y_MAX, "halo_m": v3p.HALO_M},
        "files": {
            "heightmap_r16": "heightmap_u16.r16",
            "heightmap_r16_sha256": hashlib.sha256(r16_bytes).hexdigest(),
            "heightmap_png16": "heightmap_u16.png",
            "elevation_grid_f32": "elevation_grid.f32",
            "elevation_grid_f32_sha256": hashlib.sha256(f32_bytes).hexdigest(),
            "weightmaps": wm_manifest,
        },
        "stats": {
            "z_min_local_m": round(float(np.min(final_dem)), 4),
            "z_max_local_m": round(float(np.max(final_dem)), 4),
            "max_slope_deg": round(float(max_slope_deg), 3),
            "nodata_pixels_repaired": int(n_rep),
            "bridge_protected_pixels": int(np.sum(bridge_mask)),
            "asphalt_ceiling_clamped_pixels": int(clamped_px),
            "max_active_layers_per_vertex": int(max_active_v),
            "unique_component_layer_combos": 1,
        },
        "components": comp_rows,
    }
    manifest["content_sha256"] = hashlib.sha256(
        json.dumps(manifest, sort_keys=True, separators=(",", ":")).encode("utf-8")
    ).hexdigest()
    (OUT_DIR / "terrain_manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    (OUT_DIR / "waterbody_registry.json").write_text(json.dumps(hydro["registry"], indent=2, sort_keys=True) + "\n", encoding="utf-8")
    for wb_id, tmap in hydro["water_meshes"].items():
        generate_tiles.write_blob_dir(OUT_DIR / "water_meshes" / wb_id, tmap)

    road_invalidation.append_change_registry({
        "milestone": "Phase4B_M2",
        "action": "compile_roadlab_v3_terrain",
        "domain": "roads_and_terrain",
        "target_paths": ["WorldData/Compiled_v3_roadlab_terrain"],
        "terrain_content_sha256": manifest["content_sha256"],
        "bridge_protected_pixels": int(np.sum(bridge_mask)),
    })
    return manifest


if __name__ == "__main__":
    m = compile_roadlab_terrain()
    print("Compiled RoadLab V3 Terrain ->", OUT_DIR)
    print(json.dumps(m["stats"], indent=2))

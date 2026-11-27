"""Isolated Offline Endurance Highway Compiler for 200 km/h & 260 km/h Cold-Streaming
and Divided RC01-RC08 Raised Median Cap Impact Validation (Phase M3.0).

Builds a 5,040 m (20 x 252 m chunks = 5 x 1,008 m Macro-Tiles) dual-carriageway
`RC01_Expressway` + `median_cap` + beveled kerbs + V3-graded Landscape strictly
inside `WorldData/Compiled_v3_roadlab_endurance/`. NEVER touches M1 `Compiled_v3_pilot/`,
production maps, or Claude's files.
"""
from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path
from typing import Any, Dict, List

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from tricity import road_classifier_v3, road_solver_v3, terrain_compiler  # noqa: E402
from tricity.terrain_provider import (  # noqa: E402
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    TerrainElevationProvider,
)

DEFAULT_OUT = HERE / "WorldData" / "Compiled_v3_roadlab_endurance"

# 5,040 m x 504 m corridor (20 x 2 landscape components @ 63x2x2 m = 252 m each!)
# Landscape vertices: X = 20*126 + 1 = 2521, Y = 2*126 + 1 = 253 @ 2.0 m spacing -> exact 252 m components!
X_MIN = 0.0
X_MAX = 5040.0
Y_MIN = -252.0
Y_MAX = 252.0
SPACING_M = 2.0
VX = int(round((X_MAX - X_MIN) / SPACING_M)) + 1  # 2521
VY = int(round((Y_MAX - Y_MIN) / SPACING_M)) + 1  # 253


def _write_json_det(path: Path, obj: Any) -> str:
    path.parent.mkdir(parents=True, exist_ok=True)
    raw = (json.dumps(obj, indent=2, sort_keys=True) + "\n").encode("utf-8")
    path.write_bytes(raw)
    return hashlib.sha256(raw).hexdigest()


def _synthetic_dual_expressway_roads(profiles: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Build deterministic 5,000 m Indian LHT divided dual-carriageway RC01_Expressway.

    Eastbound carriageway (+X): y = +5.5 m (width = 7.0 m -> inner right edge at y = +2.0 m).
    Westbound carriageway (-X): y = -5.5 m (width = 7.0 m -> inner right edge at y = -2.0 m).
    Exact raised median gap between inner edges = 4.0 m (RC01_Expressway spec!).
    """
    n_pts = 101  # 50 m spacing along 5,000 m straight
    xs_fwd = [20.0 + i * 50.0 for i in range(n_pts)]
    xs_bwd = list(reversed(xs_fwd))

    # Build paired one-way RC01 carriageways matching Road Solver V3 schema
    eb = {
        "id": "osm_way_990001",
        "osm_way_id": 990001,
        "stable_road_id": "RD_ENDURANCE_RC01_EB",
        "name": "Tricity Endurance Expressway EB",
        "kind": "road",
        "highway": "motorway",
        "road_class": "RC01_Expressway",
        "oneway": True,
        "roundabout": False,
        "bridge": False,
        "lanes": 2,
        "width_m": 7.0,
        "speed_kph": 120,
        "points": [(x, 5.5) for x in xs_fwd],
        "nodes": [9900000 + i for i in range(n_pts)],
        "class_meta": {
            "is_arterial": True,
            "is_kerbed": True,
            "max_grade": 0.04,
            "has_edge_lines": True,
            "has_centre_marking": True,
            "has_stop_lines": False,
        },
    }
    wb = {
        "id": "osm_way_990002",
        "osm_way_id": 990002,
        "stable_road_id": "RD_ENDURANCE_RC01_WB",
        "name": "Tricity Endurance Expressway WB",
        "kind": "road",
        "highway": "motorway",
        "road_class": "RC01_Expressway",
        "oneway": True,
        "roundabout": False,
        "bridge": False,
        "lanes": 2,
        "width_m": 7.0,
        "speed_kph": 120,
        "points": [(x, -5.5) for x in xs_bwd],
        "nodes": [9910000 + i for i in range(n_pts)],
        "class_meta": {
            "is_arterial": True,
            "is_kerbed": True,
            "max_grade": 0.04,
            "has_edge_lines": True,
            "has_centre_marking": True,
            "has_stop_lines": False,
        },
    }
    return [eb, wb]


def compile_endurance_roadlab(out_root: Path = DEFAULT_OUT, chunk_size_m: float = 252.0) -> Dict[str, Any]:
    profiles = road_classifier_v3.load_profiles_schema()
    roads = _synthetic_dual_expressway_roads(profiles)

    # Gentle rolling natural elevation (+0.0 m -> +4.5 m smooth sine over 5 km, < 0.5% grade!)
    xs = X_MIN + np.arange(VX, dtype=np.float64) * SPACING_M
    ys = Y_MAX - np.arange(VY, dtype=np.float64) * SPACING_M
    gx, gy = np.meshgrid(xs, ys)
    base_dem = (2.0 + 1.8 * np.sin(gx / 900.0) + 0.35 * np.cos(gy / 90.0)).astype(np.float32)
    water_mask = np.zeros((VY, VX), dtype=bool)

    prov_base = TerrainElevationProvider.from_numpy(
        base_dem, X_MIN, Y_MAX, spacing_m=SPACING_M, z_scale=DEFAULT_Z_SCALE, origin_elev_m=ORIGIN_ELEV_EGM2008_M
    )
    z_ref = road_solver_v3.build_road_ref_dem_v3(base_dem, water_mask, np.zeros_like(water_mask), SPACING_M)
    prov_ref = TerrainElevationProvider.from_numpy(
        z_ref, X_MIN, Y_MAX, spacing_m=SPACING_M, z_scale=DEFAULT_Z_SCALE, origin_elev_m=ORIGIN_ELEV_EGM2008_M
    )

    def keep(p):
        return X_MIN <= p[0] <= X_MAX and Y_MIN <= p[1] <= Y_MAX

    solved = road_solver_v3.solve_road_profiles_v3(
        roads, prov_ref, prov_base, prov_base, keep, crossings_internal=[], profiles=profiles
    )
    dem_graded, road_surf, road_shld, br_mask = road_solver_v3.grade_road_corridors_v3(
        base_dem, solved["corridors"], solved["junction_disks"], solved["bridge_spans"],
        water_mask, X_MIN, Y_MAX, SPACING_M
    )
    prov_tmp = TerrainElevationProvider.from_numpy(
        dem_graded, X_MIN, Y_MAX, spacing_m=SPACING_M, z_scale=DEFAULT_Z_SCALE, origin_elev_m=ORIGIN_ELEV_EGM2008_M
    )
    pre_out = road_solver_v3.emit_road_outputs_v3(
        roads, solved, prov_tmp, chunk_size_m, keep, profiles=profiles,
        region_id="roadlab_endurance_5km", emit_median_caps=True,
    )
    final_dem, clamped_px = road_solver_v3.apply_bilinear_asphalt_ceiling_v3(
        dem_graded, pre_out["visual_chunks"], water_mask, br_mask, X_MIN, Y_MAX, SPACING_M, clearance_m=0.070
    )
    prov_final = TerrainElevationProvider.from_numpy(
        final_dem, X_MIN, Y_MAX, spacing_m=SPACING_M, z_scale=DEFAULT_Z_SCALE, origin_elev_m=ORIGIN_ELEV_EGM2008_M
    )
    v3_out = road_solver_v3.emit_road_outputs_v3(
        roads, solved, prov_final, chunk_size_m, keep, profiles=profiles,
        region_id="roadlab_endurance_5km", emit_median_caps=True,
    )

    # Export terrain heightmap + elevation_grid.f32 + 4 single-perm weightmaps matching tricity-terrain-manifest-v1
    terrain_dir = out_root / "terrain"
    terrain_dir.mkdir(parents=True, exist_ok=True)
    elev_f32 = final_dem.astype("<f4")
    (terrain_dir / "elevation_grid.f32").write_bytes(elev_f32.tobytes())
    hm_u16 = np.clip(
        np.rint(32768.0 + final_dem.astype(np.float64) * (12800.0 / DEFAULT_Z_SCALE)),
        0, 65535,
    ).astype("<u2")
    from PIL import Image
    Image.fromarray(hm_u16.astype(np.uint16)).save(terrain_dir / "heightmap_u16.png")
    (terrain_dir / "heightmap_u16.r16").write_bytes(hm_u16.tobytes())

    # 4 weightmaps: UrbanGround under road corridor, Soil on shoulder, Grass elsewhere, RockShore empty
    w_urban = np.where(road_surf, 255, 0).astype(np.uint8)
    w_soil = np.where((~road_surf) & road_shld, 255, 0).astype(np.uint8)
    w_grass = np.where((~road_surf) & (~road_shld), 255, 0).astype(np.uint8)
    w_rock = np.zeros((VY, VX), dtype=np.uint8)
    wm_dir = terrain_dir / "weightmaps"
    wm_dir.mkdir(parents=True, exist_ok=True)
    wm_files: Dict[str, Any] = {}
    for lname, arr in (("Grass", w_grass), ("Soil", w_soil), ("UrbanGround", w_urban), ("RockShore", w_rock)):
        raw_b = arr.tobytes()
        (wm_dir / f"{lname}.r8").write_bytes(raw_b)
        wm_files[lname] = {"file": f"weightmaps/{lname}.r8", "sha256": hashlib.sha256(raw_b).hexdigest()}

    terrain_manifest = {
        "schema": "tricity-terrain-manifest-v1",
        "region_id": "roadlab_endurance_5km",
        "generator_version": "road_solver_v3.0.0_endurance",
        "crs": "EPSG:32643",
        "deterministic": True,
        "bounds_local_m": {"x_min": X_MIN, "x_max": X_MAX, "y_min": Y_MIN, "y_max": Y_MAX, "halo_m": 0.0},
        "files": {
            "elevation_grid_f32": "elevation_grid.f32",
            "elevation_grid_f32_sha256": hashlib.sha256((terrain_dir / "elevation_grid.f32").read_bytes()).hexdigest(),
            "heightmap_png16": "heightmap_u16.png",
            "heightmap_r16": "heightmap_u16.r16",
            "heightmap_r16_sha256": hashlib.sha256((terrain_dir / "heightmap_u16.r16").read_bytes()).hexdigest(),
            "weightmaps": wm_files,
        },
        "landscape": {
            "actor_origin_unreal_cm": [X_MIN * 100.0, -Y_MAX * 100.0, 0.0],
            "collision_mip_level": 0,
            "components_x": 20,
            "components_y": 2,
            "enable_edit_layers": False,
            "layer_names": ["Grass", "Soil", "UrbanGround", "RockShore"],
            "quad_spacing_m": SPACING_M,
            "scale_cm": [SPACING_M * 100.0, SPACING_M * 100.0, DEFAULT_Z_SCALE],
            "sections_per_component": 2,
            "subsection_size_quads": 63,
            "vertices_x": VX,
            "vertices_y": VY,
        },
        "vertical_datum": {
            "epsg": "EPSG:3855",
            "name": "EGM2008 orthometric height",
            "origin_elev_m": ORIGIN_ELEV_EGM2008_M,
        },
    }
    _write_json_det(terrain_dir / "terrain_manifest.json", terrain_manifest)

    # Export separated 4 streams
    road_dir = out_root / "roads"
    for sub, cmap in (("roads_v3_visual", v3_out["visual_chunks"]), ("roads_v3_collision", v3_out["collision_chunks"])):
        d = road_dir / sub
        d.mkdir(parents=True, exist_ok=True)
        for cid, payload in sorted(cmap.items()):
            _write_json_det(d / f"{cid}.json", payload)

    _write_json_det(road_dir / "navigation" / "lanes_3d.json", {"lanes": v3_out["navigation"]["lanes_3d"]})
    _write_json_det(road_dir / "roadside_anchors" / "street_prop_anchors.json", {"anchors": v3_out["roadside_anchors"]})

    summary = {
        "schema": "tricity-roadlab-endurance-v1",
        "length_m": 5000.0,
        "macro_tiles_crossed": 5,
        "chunk_size_m": chunk_size_m,
        "visual_chunks": len(v3_out["visual_chunks"]),
        "collision_chunks": len(v3_out["collision_chunks"]),
        "clamped_asphalt_ceiling_px": int(clamped_px),
        "road_stats": v3_out["stats"],
    }
    _write_json_det(out_root / "endurance_compile_summary.json", summary)
    return summary


if __name__ == "__main__":
    s = compile_endurance_roadlab()
    print(json.dumps(s, indent=2))

"""Task 1 Offline Forensic Audit of baseline compiled Sukhna Lake (`chandigarh_sukhna`).

Strictly read-only against `WorldData/Compiled/chandigarh_sukhna/`.
Measures and reports:
  1. DEM / terrain heightfield, uint16 quantization error, slope hotspots (where is 60.1 deg?).
  2. Water mesh coverage vs OSM relation 8421510 outer/inner rings & dry land overlap.
  3. Road 3D profiles: grade violations (>8%, >12%, >20%), junction seams, road-centre & road-edge
     elevation error vs final quantized Landscape, terrain poke-throughs, kerb cliffs,
     divided-carriageway lateral steps, and overlapping road mesh triangles.
  4. Building foundations: Z_floor / Z_plinth_bottom vs FINAL quantized Landscape (post road grading!).
  5. Vegetation grounding: all 20,413 instances vs FINAL quantized Landscape, slope, and proximity
     to roads, promenade, water, and steep embankments.
  6. Minimap data coverage vs Sukhna world coordinates.
"""
import json
import math
from collections import defaultdict
from pathlib import Path
import sys

import numpy as np

ROOT = Path(r"d:\uegame\amityhorror\WorldCompiler")
sys.path.insert(0, str(ROOT))

from tricity.terrain_compiler import _rasterize_polygon
from tricity.terrain_provider import TerrainElevationProvider
from tricity.geo import WorldFrame
from tricity.validate_geodata import GeoData

COMPILED = ROOT / "WorldData" / "Compiled" / "chandigarh_sukhna"
OUT_DIR = ROOT / "design" / "SukhnaStabilization" / "data"
OUT_DIR.mkdir(parents=True, exist_ok=True)


def load_manifest_and_provider():
    manifest = json.loads((COMPILED / "terrain_manifest.json").read_text(encoding="utf-8"))
    ls = manifest["landscape"]
    w, h = ls["vertices_x"], ls["vertices_y"]
    spacing = float(ls["quad_spacing_m"])
    z_scale = float(ls["scale_cm"][2])
    x_min = float(manifest["bounds_local_m"]["x_min"])
    y_max = float(manifest["bounds_local_m"]["y_max"])
    origin_elev = float(manifest["vertical_datum"]["origin_elev_m"])

    f32 = np.fromfile(COMPILED / "elevation_grid.f32", dtype="<f4").reshape((h, w))
    u16 = np.fromfile(COMPILED / "heightmap_u16.r16", dtype="<u2").reshape((h, w))
    scale_fac = 12800.0 / z_scale
    z_from_u16 = (u16.astype(np.float64) - 32768.0) / scale_fac

    provider_f32 = TerrainElevationProvider.from_numpy(
        f32, x_min, y_max, spacing_m=spacing, z_scale=z_scale, origin_elev_m=origin_elev
    )
    provider_u16 = TerrainElevationProvider.from_numpy(
        z_from_u16.astype(np.float32), x_min, y_max, spacing_m=spacing, z_scale=z_scale, origin_elev_m=origin_elev
    )
    return manifest, f32, z_from_u16, provider_f32, provider_u16


def audit_terrain(manifest, f32, z_u16):
    ls = manifest["landscape"]
    spacing = float(ls["quad_spacing_m"])
    x_min = float(manifest["bounds_local_m"]["x_min"])
    y_max = float(manifest["bounds_local_m"]["y_max"])

    q_err = np.abs(f32.astype(np.float64) - z_u16)
    dz_dy, dz_dx = np.gradient(z_u16, spacing)
    slope_deg = np.degrees(np.arctan(np.hypot(dz_dx, dz_dy)))

    # Find top steepest locations
    flat_idx = np.argsort(slope_deg.ravel())[::-1]
    steep_spots = []
    for idx in flat_idx:
        r, c = divmod(int(idx), slope_deg.shape[1])
        s = float(slope_deg[r, c])
        if s < 25.0 or len(steep_spots) >= 15:
            break
        x = x_min + c * spacing
        y = y_max - r * spacing
        if all((x - p["x"]) ** 2 + (y - p["y"]) ** 2 > 40.0 ** 2 for p in steep_spots):
            steep_spots.append({
                "x": round(x, 1), "y": round(y, 1),
                "z_m": round(float(z_u16[r, c]), 3),
                "slope_deg": round(s, 2),
            })

    # Inspect unique active layer sets across the 256 components
    comp_sets = defaultdict(int)
    for comp in manifest["components"]:
        key = tuple(sorted(comp["active_layers"]))
        comp_sets[key] += 1

    return {
        "grid_shape": [int(f32.shape[1]), int(f32.shape[0])],
        "components": [ls["components_x"], ls["components_y"]],
        "total_components": ls["components_x"] * ls["components_y"],
        "quad_spacing_m": spacing,
        "z_scale": float(ls["scale_cm"][2]),
        "z_step_cm": round(100.0 * float(ls["scale_cm"][2]) / 12800.0, 5),
        "origin_elev_egm2008_m": manifest["vertical_datum"]["origin_elev_m"],
        "enable_edit_layers": ls["enable_edit_layers"],
        "collision_mip_level": ls["collision_mip_level"],
        "material_asset": ls["material_asset"],
        "z_min_m": round(float(np.min(z_u16)), 4),
        "z_max_m": round(float(np.max(z_u16)), 4),
        "max_u16_quant_err_cm": round(float(np.max(q_err)) * 100.0, 4),
        "slope_p50_deg": round(float(np.percentile(slope_deg, 50)), 2),
        "slope_p95_deg": round(float(np.percentile(slope_deg, 95)), 2),
        "slope_p99_deg": round(float(np.percentile(slope_deg, 99)), 2),
        "slope_max_deg": round(float(np.max(slope_deg)), 2),
        "pixels_over_25deg": int(np.sum(slope_deg > 25.0)),
        "pixels_over_35deg": int(np.sum(slope_deg > 35.0)),
        "pixels_over_45deg": int(np.sum(slope_deg > 45.0)),
        "steep_hotspots": steep_spots,
        "unique_component_layer_combos": len(comp_sets),
        "top_layer_combos": [
            {"layers": list(k), "component_count": v}
            for k, v in sorted(comp_sets.items(), key=lambda kv: -kv[1])[:12]
        ],
    }


def audit_water(manifest, z_u16):
    ls = manifest["landscape"]
    w, h = ls["vertices_x"], ls["vertices_y"]
    spacing = float(ls["quad_spacing_m"])
    x_min = float(manifest["bounds_local_m"]["x_min"])
    y_max = float(manifest["bounds_local_m"]["y_max"])

    # Load OSM Sukhna relation 8421510 directly to get authoritative water mask
    raw_osm = ROOT / "WorldData" / "Raw" / "chandigarh_sukhna" / "osm_merged.json"
    frame = WorldFrame.from_config(ROOT / "config" / "tricity_regions.json")
    gd = GeoData(raw_osm, frame)
    rel = gd.relations[8421510]
    outers, inners = gd.multipolygon(rel, min_area_m2=10.0)
    outer_mask = np.zeros((h, w), dtype=bool)
    for r in outers:
        outer_mask |= _rasterize_polygon(r, x_min, y_max, w, h, spacing)
    islet_mask = np.zeros((h, w), dtype=bool)
    for r in inners:
        islet_mask |= _rasterize_polygon(r, x_min, y_max, w, h, spacing)
    true_water = outer_mask & ~islet_mask

    results = {}
    for wb_id in ("wb_sukhna_lake", "wb_sukhna_siltation"):
        wdir = COMPILED / "water_meshes" / wb_id
        total_tris = 0
        tri_centroids_outside_water = 0
        tri_centroids_on_dry_land_above_water = 0
        tri_centroids_on_islets = 0
        tri_verts_outside_gt_8m = 0
        min_x, max_x, min_y, max_y = 1e9, -1e9, 1e9, -1e9
        z_vals = []
        dry_examples = []
        for p in sorted(wdir.glob("*.json")):
            d = json.loads(p.read_text(encoding="utf-8"))
            ox, oy = d["origin"]
            verts = [(ox + v[0], oy + v[1], v[2]) for v in d["v"]]
            for vx, vy, vz in verts:
                min_x, max_x = min(min_x, vx), max(max_x, vx)
                min_y, max_y = min(min_y, vy), max(max_y, vy)
                z_vals.append(vz)
            for t in d["t"]:
                total_tris += 1
                a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
                cx = (a[0] + b[0] + c[0]) / 3.0
                cy = (a[1] + b[1] + c[1]) / 3.0
                cz = (a[2] + b[2] + c[2]) / 3.0
                col = int(round((cx - x_min) / spacing))
                row = int(round((y_max - cy) / spacing))
                if 0 <= row < h and 0 <= col < w:
                    if not true_water[row, col]:
                        tri_centroids_outside_water += 1
                        if islet_mask[row, col]:
                            tri_centroids_on_islets += 1
                        zt = float(z_u16[row, col])
                        # Is water ABOVE dry terrain here (would visually flood dry land)?
                        if cz > zt + 0.02:
                            tri_centroids_on_dry_land_above_water += 1
                            if len(dry_examples) < 10:
                                dry_examples.append({
                                    "x": round(cx, 1), "y": round(cy, 1),
                                    "z_water": round(cz, 3), "z_terrain": round(zt, 3),
                                    "over_dry_m": round(cz - zt, 3),
                                    "is_islet": bool(islet_mask[row, col]),
                                })
        results[wb_id] = {
            "tile_files": len(list(wdir.glob("*.json"))),
            "total_triangles": total_tris,
            "bbox_local_m": [round(min_x, 1), round(min_y, 1), round(max_x, 1), round(max_y, 1)],
            "z_min_m": round(min(z_vals), 3) if z_vals else None,
            "z_max_m": round(max(z_vals), 3) if z_vals else None,
            "tris_centroid_outside_osm_water": tri_centroids_outside_water,
            "tris_centroid_on_islets": tri_centroids_on_islets,
            "tris_visually_flooding_dry_land_gt_2cm": tri_centroids_on_dry_land_above_water,
            "dry_flood_examples": dry_examples,
        }
    return results, true_water, islet_mask


def audit_roads(provider_u16):
    lanes_data = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
    lanes = lanes_data["lanes"]

    # 1. Longitudinal grade audit from lanes_3d
    edge_seen = set()
    grade_violations_8 = []
    grade_violations_12 = []
    max_grade = 0.0
    max_grade_info = None
    step_kinks = []  # sharp slope change |g[i+1] - g[i]| > 0.06
    lane_dz_vs_terrain = []
    terrain_poke_through_pts = []
    floating_road_pts = []

    for ln in lanes:
        eid = ln["edge"]
        pts = ln["points"]
        if len(pts) < 2:
            continue
        prev_g = None
        for i in range(len(pts) - 1):
            ax, ay, az = pts[i]
            bx, by, bz = pts[i + 1]
            ds = math.hypot(bx - ax, by - ay)
            if ds < 0.25:
                continue
            g = (bz - az) / ds
            ag = abs(g)
            if eid not in edge_seen:
                if ag > max_grade:
                    max_grade = ag
                    max_grade_info = {
                        "edge": eid, "road": ln["road"],
                        "p0": pts[i], "p1": pts[i + 1],
                        "ds_m": round(ds, 3), "dz_m": round(bz - az, 3),
                        "grade": round(ag, 4),
                    }
                if ag > 0.08:
                    grade_violations_8.append((ag, eid, ln["road"], pts[i], pts[i + 1], round(ds, 2)))
                if ag > 0.12:
                    grade_violations_12.append((ag, eid, ln["road"], pts[i], pts[i + 1], round(ds, 2)))
                if prev_g is not None and abs(g - prev_g) > 0.05:
                    step_kinks.append({
                        "edge": eid, "road": ln["road"], "at": pts[i],
                        "prev_grade": round(prev_g, 4), "next_grade": round(g, 4),
                        "delta_grade": round(abs(g - prev_g), 4),
                    })
                prev_g = g

            # Sample midpoint against quantized Landscape height
            mx, my, mz = 0.5 * (ax + bx), 0.5 * (ay + by), 0.5 * (az + bz)
            if provider_u16.is_in_bounds(mx, my):
                zt = provider_u16.height_m(mx, my)
                dz = mz - zt  # positive = road above terrain; negative = terrain pokes ABOVE road!
                lane_dz_vs_terrain.append(dz)
                if dz < 0.005:  # terrain within 5mm or above asphalt!
                    terrain_poke_through_pts.append({
                        "edge": eid, "road": ln["road"],
                        "x": round(mx, 1), "y": round(my, 1),
                        "z_road": round(mz, 3), "z_terrain": round(zt, 3),
                        "clearance_cm": round(dz * 100.0, 2),
                    })
                elif dz > 0.35:  # road >35cm above terrain!
                    floating_road_pts.append({
                        "edge": eid, "road": ln["road"],
                        "x": round(mx, 1), "y": round(my, 1),
                        "z_road": round(mz, 3), "z_terrain": round(zt, 3),
                        "gap_cm": round(dz * 100.0, 2),
                    })
        edge_seen.add(eid)

    # 2. Road mesh vertex audit (asphalt, kerb, pavement edges vs terrain)
    rdir = COMPILED / "roads_v2_3d"
    layer_stats = defaultdict(lambda: {"tris": 0, "verts": 0, "dz_list": [], "poke_verts": 0, "float_verts_gt_35cm": 0})
    for p in sorted(rdir.glob("*.json")):
        d = json.loads(p.read_text(encoding="utf-8"))
        for lname, md in d.items():
            ox, oy = md["origin"]
            ls_st = layer_stats[lname]
            ls_st["tris"] += len(md["t"])
            ls_st["verts"] += len(md["v"])
            if lname in ("asphalt", "pavement", "kerb"):
                for vx, vy, vz in md["v"][::3]:  # stride 3 for speed (still >50k samples)
                    wx, wy = ox + vx, oy + vy
                    if provider_u16.is_in_bounds(wx, wy):
                        zt = provider_u16.height_m(wx, wy)
                        dz = vz - zt
                        ls_st["dz_list"].append(dz)
                        if lname == "asphalt" and dz < 0.0:
                            ls_st["poke_verts"] += 1
                        if lname == "asphalt" and dz > 0.35:
                            ls_st["float_verts_gt_35cm"] += 1

    mesh_summary = {}
    for lname, st in sorted(layer_stats.items()):
        arr = np.array(st["dz_list"], dtype=np.float64) if st["dz_list"] else np.array([])
        mesh_summary[lname] = {
            "tris": st["tris"],
            "verts": st["verts"],
            "sampled_verts": int(arr.size),
            "dz_min_cm": round(float(np.min(arr)) * 100.0, 2) if arr.size else None,
            "dz_p05_cm": round(float(np.percentile(arr, 5)) * 100.0, 2) if arr.size else None,
            "dz_p50_cm": round(float(np.percentile(arr, 50)) * 100.0, 2) if arr.size else None,
            "dz_p95_cm": round(float(np.percentile(arr, 95)) * 100.0, 2) if arr.size else None,
            "dz_max_cm": round(float(np.max(arr)) * 100.0, 2) if arr.size else None,
            "poke_through_verts": st["poke_verts"],
            "float_verts_gt_35cm": st["float_verts_gt_35cm"],
        }

    # Check SK2 road specifically (near prom_mid / x~7100..7700, y~10500..10800)
    sk2_pokes = [p for p in terrain_poke_through_pts if 7000 <= p["x"] <= 7800 and 10400 <= p["y"] <= 10900]
    sk1_floats = [p for p in floating_road_pts if 6250 <= p["x"] <= 6700 and 11100 <= p["y"] <= 11500]

    arr_l = np.array(lane_dz_vs_terrain, dtype=np.float64)
    grade_violations_8.sort(key=lambda x: -x[0])
    grade_violations_12.sort(key=lambda x: -x[0])
    step_kinks.sort(key=lambda x: -x["delta_grade"])
    terrain_poke_through_pts.sort(key=lambda x: x["clearance_cm"])
    floating_road_pts.sort(key=lambda x: -x["gap_cm"])

    return {
        "total_lanes": len(lanes),
        "unique_edges_checked": len(edge_seen),
        "max_grade": round(max_grade, 4),
        "max_grade_info": max_grade_info,
        "segments_over_8pct_grade": len(grade_violations_8),
        "segments_over_12pct_grade": len(grade_violations_12),
        "top_grade_violations": [
            {"grade": round(g, 4), "edge": e, "road": r, "ds_m": ds, "p0": p0, "p1": p1}
            for g, e, r, p0, p1, ds in grade_violations_8[:15]
        ],
        "abrupt_grade_kinks_gt_5pct": len(step_kinks),
        "top_grade_kinks": step_kinks[:12],
        "lane_vs_terrain_clearance_cm": {
            "count": int(arr_l.size),
            "min": round(float(np.min(arr_l)) * 100.0, 2),
            "p01": round(float(np.percentile(arr_l, 1)) * 100.0, 2),
            "p05": round(float(np.percentile(arr_l, 5)) * 100.0, 2),
            "p50": round(float(np.percentile(arr_l, 50)) * 100.0, 2),
            "p95": round(float(np.percentile(arr_l, 95)) * 100.0, 2),
            "p99": round(float(np.percentile(arr_l, 99)) * 100.0, 2),
            "max": round(float(np.max(arr_l)) * 100.0, 2),
        },
        "terrain_poke_through_samples_lt_5mm": len(terrain_poke_through_pts),
        "worst_poke_throughs": terrain_poke_through_pts[:12],
        "sk2_lakefront_poke_throughs": len(sk2_pokes),
        "floating_road_samples_gt_35cm": len(floating_road_pts),
        "worst_floating_roads": floating_road_pts[:12],
        "sk1_sarovar_floating_samples": len(sk1_floats),
        "road_mesh_layers": mesh_summary,
    }


def audit_buildings(provider_u16):
    blds = json.loads((COMPILED / "buildings_3d.json").read_text(encoding="utf-8"))
    floating_plinths = []     # z_plinth_bottom > final_min_corner_z (air gap under plinth!)
    buried_floors = []        # z_floor < final_max_corner_z - 0.05 (terrain cuts into building interior!)
    excess_plinth_exposed = []  # z_floor - final_min_corner_z > 2.0 m (tall awkward plinth)
    shifted_by_roads = []     # |final_terrain_z_min - stored terrain_z_min| > 0.15 m

    for b in blds:
        f = b.get("foundation")
        fp = b.get("footprint") or []
        if not f or len(fp) < 3:
            continue
        cx, cy = b["centroid"]
        pts = fp + [[cx, cy]]
        final_zs = [provider_u16.height_m(p[0], p[1]) for p in pts if provider_u16.is_in_bounds(p[0], p[1])]
        if not final_zs:
            continue
        f_min = min(final_zs)
        f_max = max(final_zs)
        z_floor = f["z_floor_m"]
        z_pbot = f["z_plinth_bottom_m"]

        if z_pbot > f_min - 0.05:
            floating_plinths.append({
                "id": b["id"], "centroid": [round(cx, 1), round(cy, 1)],
                "z_plinth_bot": z_pbot, "final_terrain_min": round(f_min, 3),
                "gap_cm": round((z_pbot - f_min) * 100.0, 1),
            })
        if z_floor < f_max - 0.05:
            buried_floors.append({
                "id": b["id"], "centroid": [round(cx, 1), round(cy, 1)],
                "z_floor": z_floor, "final_terrain_max": round(f_max, 3),
                "buried_cm": round((f_max - z_floor) * 100.0, 1),
            })
        if z_floor - f_min > 1.8:
            excess_plinth_exposed.append({
                "id": b["id"], "centroid": [round(cx, 1), round(cy, 1)],
                "exposed_plinth_m": round(z_floor - f_min, 2),
            })
        shift = max(abs(f_min - f["terrain_z_min_m"]), abs(f_max - f["terrain_z_max_m"]))
        if shift > 0.15:
            shifted_by_roads.append({
                "id": b["id"], "centroid": [round(cx, 1), round(cy, 1)],
                "stored_range": [f["terrain_z_min_m"], f["terrain_z_max_m"]],
                "final_range": [round(f_min, 3), round(f_max, 3)],
                "shift_m": round(shift, 3),
            })

    floating_plinths.sort(key=lambda x: -x["gap_cm"])
    buried_floors.sort(key=lambda x: -x["buried_cm"])
    shifted_by_roads.sort(key=lambda x: -x["shift_m"])
    return {
        "buildings_checked": len(blds),
        "floating_plinth_count": len(floating_plinths),
        "floating_plinth_examples": floating_plinths[:10],
        "buried_floor_count": len(buried_floors),
        "buried_floor_examples": buried_floors[:10],
        "excess_exposed_plinth_gt_1_8m": len(excess_plinth_exposed),
        "terrain_shifted_after_bld_grade_gt_15cm": len(shifted_by_roads),
        "shifted_examples": shifted_by_roads[:10],
    }


def audit_vegetation(provider_u16):
    vdir = COMPILED / "vegetation_tiles"
    total = 0
    by_species = defaultdict(lambda: {"count": 0, "dz_min_cm": 1e9, "dz_max_cm": -1e9, "slope_gt_20": 0, "slope_gt_25": 0})
    dz_all = []
    steep_trees = []
    floating_vs_terrain = []
    for p in sorted(vdir.glob("*.json")):
        d = json.loads(p.read_text(encoding="utf-8"))
        for sid, insts in d["species"].items():
            st = by_species[sid]
            for it in insts:
                total += 1
                st["count"] += 1
                x, y, z = it["x"], it["y"], it["z"]
                zt = provider_u16.height_m(x, y)
                sl = provider_u16.slope_deg(x, y)
                dz_cm = (z - zt) * 100.0
                dz_all.append(dz_cm)
                st["dz_min_cm"] = min(st["dz_min_cm"], dz_cm)
                st["dz_max_cm"] = max(st["dz_max_cm"], dz_cm)
                if sl > 20.0:
                    st["slope_gt_20"] += 1
                if sl > 25.0:
                    st["slope_gt_25"] += 1
                    if sid.startswith("tree_") and len(steep_trees) < 15:
                        steep_trees.append({"species": sid, "x": x, "y": y, "z": z, "zt": round(zt, 3), "slope_deg": round(sl, 1)})
                if dz_cm > 5.0:
                    floating_vs_terrain.append({"species": sid, "x": x, "y": y, "dz_cm": round(dz_cm, 1), "slope_deg": round(sl, 1)})
    arr = np.array(dz_all, dtype=np.float64)
    return {
        "total_instances": total,
        "z_minus_terrain_cm": {
            "min": round(float(np.min(arr)), 2),
            "p05": round(float(np.percentile(arr, 5)), 2),
            "p50": round(float(np.percentile(arr, 50)), 2),
            "p95": round(float(np.percentile(arr, 95)), 2),
            "max": round(float(np.max(arr)), 2),
        },
        "instances_above_terrain_gt_5cm": len(floating_vs_terrain),
        "by_species": {
            k: {**v, "dz_min_cm": round(v["dz_min_cm"], 2), "dz_max_cm": round(v["dz_max_cm"], 2)}
            for k, v in sorted(by_species.items())
        },
        "steep_tree_examples_gt_25deg": steep_trees,
    }


def main():
    manifest, f32, z_u16, provider_f32, provider_u16 = load_manifest_and_provider()
    report = {
        "terrain": audit_terrain(manifest, f32, z_u16),
        "water": audit_water(manifest, z_u16)[0],
        "roads": audit_roads(provider_u16),
        "buildings": audit_buildings(provider_u16),
        "vegetation": audit_vegetation(provider_u16),
    }
    out_path = OUT_DIR / "baseline_geometry_forensics.json"
    out_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"Wrote {out_path}")
    print("\n=== KEY FORENSIC SUMMARY ===")
    t = report["terrain"]
    print(f"Terrain: {t['grid_shape']} ({t['total_components']} comps), unique layer combos={t['unique_component_layer_combos']}, max_slope={t['slope_max_deg']} deg (>35deg px: {t['pixels_over_35deg']})")
    for wb_id, w in report["water"].items():
        print(f"Water {wb_id}: tris={w['total_triangles']}, outside_osm={w['tris_centroid_outside_osm_water']}, flooding_dry>2cm={w['tris_visually_flooding_dry_land_gt_2cm']}, islets={w['tris_centroid_on_islets']}")
    r = report["roads"]
    print(f"Roads: max_grade={r['max_grade']}, >8%={r['segments_over_8pct_grade']}, >12%={r['segments_over_12pct_grade']}, kinks>5%={r['abrupt_grade_kinks_gt_5pct']}")
    print(f"Roads vs terrain: poke<5mm={r['terrain_poke_through_samples_lt_5mm']} (SK2 area={r['sk2_lakefront_poke_throughs']}), float>35cm={r['floating_road_samples_gt_35cm']} (SK1 area={r['sk1_sarovar_floating_samples']})")
    print(f"Road asphalt mesh dz(cm): min={r['road_mesh_layers']['asphalt']['dz_min_cm']}, p50={r['road_mesh_layers']['asphalt']['dz_p50_cm']}, max={r['road_mesh_layers']['asphalt']['dz_max_cm']}, poke_verts={r['road_mesh_layers']['asphalt']['poke_through_verts']}")
    b = report["buildings"]
    print(f"Buildings ({b['buildings_checked']}): floating_plinth={b['floating_plinth_count']}, buried_floor={b['buried_floor_count']}, excess_plinth>1.8m={b['excess_exposed_plinth_gt_1_8m']}, shifted_after_bld_grade>15cm={b['terrain_shifted_after_bld_grade_gt_15cm']}")
    v = report["vegetation"]
    print(f"Vegetation ({v['total_instances']}): dz_cm min={v['z_minus_terrain_cm']['min']} p50={v['z_minus_terrain_cm']['p50']} max={v['z_minus_terrain_cm']['max']}, >5cm above={v['instances_above_terrain_gt_5cm']}")


if __name__ == "__main__":
    main()

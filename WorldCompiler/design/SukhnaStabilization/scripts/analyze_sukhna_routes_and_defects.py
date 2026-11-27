"""Analyze Sukhna road network topology, divided carriageways, roundabouts, long straight corridors,
and DEM anomalies to design both the Task 2/3 stabilization fixes and Task 4/5 test routes."""
import json
import math
from collections import defaultdict
from pathlib import Path
import numpy as np

COMPILED = Path(r"d:\uegame\amityhorror\WorldCompiler\WorldData\Compiled\chandigarh_sukhna")
OUT = Path(r"d:\uegame\amityhorror\WorldCompiler\design\SukhnaStabilization\data\sukhna_network_analysis.json")

roads_doc = json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))
lanes_doc = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
manifest = json.loads((COMPILED / "terrain_manifest.json").read_text(encoding="utf-8"))

roads = roads_doc["roads"]
lanes = lanes_doc["lanes"]
conns = lanes_doc["connections"]

# 1. Inspect road classes, names, roundabouts, oneway
by_hwy = defaultdict(int)
roundabouts = []
named_arterials = defaultdict(list)

for r in roads:
    by_hwy[f"{r['kind']}:{r['highway']}"] += 1
    if r.get("roundabout"):
        pts = r["points"]
        cx = sum(p[0] for p in pts) / len(pts)
        cy = sum(p[1] for p in pts) / len(pts)
        rad = sum(math.hypot(p[0] - cx, p[1] - cy) for p in pts) / len(pts)
        roundabouts.append({
            "id": r["id"], "name": r.get("name", ""), "highway": r["highway"],
            "width_m": r["width_m"], "center_m": [round(cx, 1), round(cy, 1)],
            "approx_radius_m": round(rad, 1), "pts_count": len(pts),
        })
    if r.get("kind") == "road" and r.get("highway") in ("trunk", "primary", "secondary", "tertiary"):
        nm = r.get("name") or "(unnamed)"
        pts = r["points"]
        L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
        named_arterials[nm].append({
            "id": r["id"], "highway": r["highway"], "width_m": r["width_m"],
            "oneway": r.get("oneway", False), "length_m": round(L, 1),
            "start": [round(pts[0][0], 1), round(pts[0][1], 1)],
            "end": [round(pts[-1][0], 1), round(pts[-1][1], 1)],
        })

# 2. Find longest continuous lane chains (connected through lane connections with small heading change)
lane_by_id = {l["id"]: l for l in lanes}
out_links = defaultdict(list)
for c in conns:
    out_links[c["from"]].append(c["to"])

def lane_dir_end(l, at_end=True):
    pts = l["points"]
    a, b = (pts[-2], pts[-1]) if at_end else (pts[0], pts[1])
    dx, dy = b[0] - a[0], b[1] - a[1]
    L = max(math.hypot(dx, dy), 1e-6)
    return dx / L, dy / L

# Trace greedy straightest paths from each arterial lane
road_by_id = {r["id"]: r for r in roads}
long_corridors = []
for l in lanes:
    r = road_by_id.get(l["road"])
    if not r or r["highway"] not in ("trunk", "primary", "secondary", "tertiary") or r.get("roundabout"):
        continue
    if l["length_m"] < 40.0:
        continue
    chain = [l["id"]]
    seen = {l["id"]}
    total_len = l["length_m"]
    cur = l
    while True:
        d0 = lane_dir_end(cur, True)
        best_next = None
        best_dot = 0.85  # within ~32 deg turn
        for nxt_id in out_links.get(cur["id"], []):
            if nxt_id in seen:
                continue
            nxt = lane_by_id.get(nxt_id)
            if not nxt:
                continue
            nr = road_by_id.get(nxt["road"])
            if not nr or nr.get("roundabout"):
                continue
            d1 = lane_dir_end(nxt, False)
            dot = d0[0] * d1[0] + d0[1] * d1[1]
            if dot > best_dot:
                best_dot = dot
                best_next = nxt
        if best_next is None:
            break
        chain.append(best_next["id"])
        seen.add(best_next["id"])
        total_len += best_next["length_m"]
        cur = best_next
        if total_len > 2500.0:
            break
    if total_len >= 500.0:
        p_start = lane_by_id[chain[0]]["points"][0]
        p_end = lane_by_id[chain[-1]]["points"][-1]
        straight_d = math.hypot(p_end[0] - p_start[0], p_end[1] - p_start[1])
        # Check how many 512m macro-tile boundaries it crosses
        tiles = set()
        for lid in chain:
            for pt in lane_by_id[lid]["points"]:
                tiles.add((int(math.floor(pt[0] / 512.0)), int(math.floor(pt[1] / 512.0))))
        long_corridors.append({
            "name": r.get("name", ""),
            "highway": r["highway"],
            "start_lane": chain[0],
            "lanes_count": len(chain),
            "total_len_m": round(total_len, 1),
            "straight_dist_m": round(straight_d, 1),
            "straightness": round(straight_d / max(total_len, 1.0), 3),
            "macro_tiles_crossed": len(tiles),
            "start_m": [round(p_start[0], 1), round(p_start[1], 1), round(p_start[2], 2)],
            "end_m": [round(p_end[0], 1), round(p_end[1], 1), round(p_end[2], 2)],
            "chain": chain,
        })

# Deduplicate corridors by overlapping start/end
long_corridors.sort(key=lambda c: (-c["straightness"] * c["total_len_m"]))
picked_corridors = []
used_lanes = set()
for c in long_corridors:
    if len(set(c["chain"]) & used_lanes) > 0:
        continue
    picked_corridors.append(c)
    used_lanes.update(c["chain"])
    if len(picked_corridors) >= 12:
        break

# 3. Check raw Copernicus DEM profile along Sarovar Path (`osm_way_129584352`) to check DSM bumps
ls = manifest["landscape"]
w, h = ls["vertices_x"], ls["vertices_y"]
spacing = float(ls["quad_spacing_m"])
z_scale = float(ls["scale_cm"][2])
x_min = float(manifest["bounds_local_m"]["x_min"])
y_max = float(manifest["bounds_local_m"]["y_max"])
base_u16 = np.fromfile(COMPILED / "layers" / "base_dem.r16", dtype="<u2").reshape((h, w))
base_z = (base_u16.astype(np.float64) - 32768.0) / (12800.0 / z_scale)
final_f32 = np.fromfile(COMPILED / "elevation_grid.f32", dtype="<f4").reshape((h, w))

sarovar_lanes = [l for l in lanes if l["road"] == "osm_way_129584352"]
sarovar_profile = []
for l in sarovar_lanes[:2]:
    for p in l["points"][::3]:
        c = max(0, min(w - 1, int(round((p[0] - x_min) / spacing))))
        r_i = max(0, min(h - 1, int(round((y_max - p[1]) / spacing))))
        sarovar_profile.append({
            "x": round(p[0], 1), "y": round(p[1], 1),
            "z_lane": round(p[2], 3),
            "z_base_dem": round(float(base_z[r_i, c]), 3),
            "z_final_dem": round(float(final_f32[r_i, c]), 3),
        })

# 4. Check for close parallel roads (divided carriageways) with Z discrepancy > 20 cm
parallel_steps = []
arterial_lanes = [l for l in lanes if road_by_id.get(l["road"], {}).get("highway") in ("trunk", "primary", "secondary", "tertiary")]
# Sample midpoints of arterial lanes and look for nearby lanes within 3..14m
mids = []
for l in arterial_lanes:
    pts = l["points"]
    for i in range(0, len(pts), 4):
        mids.append((l["road"], l["edge"], pts[i][0], pts[i][1], pts[i][2]))
for i in range(len(mids)):
    r1, e1, x1, y1, z1 = mids[i]
    for j in range(i + 1, len(mids)):
        r2, e2, x2, y2, z2 = mids[j]
        if r1 == r2 or e1 == e2:
            continue
        dx, dy = x2 - x1, y2 - y1
        if abs(dx) > 14.0 or abs(dy) > 14.0:
            continue
        d = math.hypot(dx, dy)
        if 3.0 <= d <= 14.0 and abs(z2 - z1) > 0.25:
            parallel_steps.append({
                "road1": r1, "road2": r2,
                "at": [round(x1, 1), round(y1, 1)],
                "dist_m": round(d, 2), "dz_m": round(abs(z2 - z1), 3),
                "z1": round(z1, 3), "z2": round(z2, 3),
            })
parallel_steps.sort(key=lambda x: -x["dz_m"])

out_obj = {
    "highway_counts": dict(sorted(by_hwy.items())),
    "roundabout_count": len(roundabouts),
    "roundabouts": roundabouts,
    "named_arterial_summary": {
        nm: {"ways": len(ws), "total_len_m": round(sum(w["length_m"] for w in ws), 1)}
        for nm, ws in sorted(named_arterials.items(), key=lambda kv: -sum(w["length_m"] for w in kv[1]))[:20]
    },
    "top_long_corridors": picked_corridors,
    "sarovar_dem_profile_sample": sarovar_profile[:25],
    "parallel_carriageway_z_steps_gt_25cm": len(parallel_steps),
    "worst_parallel_steps": parallel_steps[:15],
}
OUT.write_text(json.dumps(out_obj, indent=2), encoding="utf-8")
print("Wrote", OUT)
print("Roundabouts:", len(roundabouts), roundabouts[:5])
print("Parallel steps >25cm:", len(parallel_steps))
if parallel_steps:
    print("Worst parallel step:", parallel_steps[0])
print("Top corridors:")
for c in picked_corridors[:8]:
    print(f"  {c['name'] or '(unnamed)'} [{c['highway']}]: len={c['total_len_m']}m, straight={c['straightness']}, tiles={c['macro_tiles_crossed']}, start={c['start_m']}")

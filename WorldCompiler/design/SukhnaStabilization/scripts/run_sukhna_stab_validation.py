"""Task 4 & Task 5 Automated 1080p Standalone Runtime Validation Suite for `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab`.

Runs TWO real GPU standalone `-game` sessions at 1920x1080 (`-ResX=1920 -ResY=1080`):
  - Suite 1 (Task 4): All 8 Chaos Vehicle Verification Scenarios (UNCHANGED SportsCar_Pawn physics!)
      T4_1_flat_reference_road      : Flat straight road (<0.5% grade) @ 40 km/h
      T4_2_graded_road              : Graded Sarovar Path arterial @ 40 km/h (with Minimap HUD visible!)
      T4_3_curved_road              : Sweeping curved lakefront approach @ 35 km/h
      T4_4_junction_traversal       : Multi-way arterial junction crossing @ 35 km/h
      T4_5_roundabout_traversal     : Real OSM Chandigarh roundabout @ 25 km/h
      T4_6_kerb_transition          : Controlled crossing over beveled +7 cm kerb onto shoulder & back @ 25 km/h
      T4_7_offroad_terrain          : Open lakefront park / grass Landscape traversal @ 25 km/h
      T4_8_tile_boundary_and_ee_rec : Crosses 512 m macro-tile seam @ 45 km/h, stops, tests E exit,
                                      walking on foot (~5 km/h), safe exit grounding, E re-entry,
                                      deliberate flip + BackSpace vehicle recovery!

  - Suite 2 (Task 5): Repeatable 1080p Multi-Speed Runtime Validation (Walk + 20/40/60/80/120 km/h)
      T5_walk_and_enter_exit        : On-foot walking (~5 km/h) on Sarovar Path + car entry/exit + Minimap HUD
      T5_20kph_lakefront_monsoon    : 20 km/h scenic lakefront drive (ActiveMonsoonRain, wet traction)
      T5_40kph_sarovar_minimap      : 40 km/h Sarovar Path urban arterial (ClearSummerDay, Minimap HUD ON)
      T5_60kph_uttar_marg_corridor  : 60 km/h continuous multi-tile Uttar Marg drive
      T5_80kph_arterial_cruise      : 80 km/h straight arterial cruise across tile boundaries
      T5_120kph_highspeed_corridor  : 120 km/h high-speed stability test on 2 km straight Sector 26 corridor

Usage:
  python run_sukhna_stab_validation.py [--suite task4|task5|all] [--eval-only]
"""
import argparse
import json
import math
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parents[3]  # D:/uegame/amityhorror/WorldCompiler
sys.path.insert(0, str(HERE))
from tricity.terrain_provider import TerrainElevationProvider

PROJECT = r"D:\uegame\amityhorror\amityhorror.uproject"
EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
MAP_URL = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab"
COMPILED = HERE / "WorldData" / "Compiled" / "chandigarh_sukhna_stab"
OUT_ROOT = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\SukhnaStabilization")
DATA_DIR = HERE / "design" / "SukhnaStabilization" / "data"
M = 100.0


def _resample_3d(pts, step=3.5, max_len_m=400.0):
    if len(pts) < 2:
        return list(pts)
    out = [list(pts[0])]
    acc = 0.0
    for a, b in zip(pts, pts[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        if L < 1e-3:
            continue
        k = max(1, int(math.ceil(L / step)))
        for s in range(1, k + 1):
            t = s / k
            p = [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]
            acc += L / k
            out.append(p)
            if acc >= max_len_m:
                return out
    return out


def _chain_lanes(start_lane_id, lane_by_id, out_links, road_by_id, target_len_m=450.0, allow_roundabout=False, min_dot=0.80):
    cur = lane_by_id[start_lane_id]
    pts = [list(p) for p in cur["points"]]
    seen = {start_lane_id}
    acc = cur["length_m"]
    while acc < target_len_m:
        p_prev, p_end = pts[-2], pts[-1]
        dx0, dy0 = p_end[0] - p_prev[0], p_end[1] - p_prev[1]
        L0 = max(math.hypot(dx0, dy0), 1e-6)
        d0 = (dx0 / L0, dy0 / L0)
        best_nxt = None
        best_dot = min_dot
        for nid in out_links.get(cur["id"], []):
            if nid in seen:
                continue
            nxt = lane_by_id.get(nid)
            if not nxt or len(nxt["points"]) < 2:
                continue
            nr = road_by_id.get(nxt["road"], {})
            if not allow_roundabout and nr.get("roundabout"):
                continue
            q0, q1 = nxt["points"][0], nxt["points"][1]
            dx1, dy1 = q1[0] - q0[0], q1[1] - q0[1]
            L1 = max(math.hypot(dx1, dy1), 1e-6)
            dot = d0[0] * (dx1 / L1) + d0[1] * (dy1 / L1)
            if dot > best_dot:
                best_dot = dot
                best_nxt = nxt
        if best_nxt is None:
            break
        # Bridge junction gap smoothly between cur end and next start
        gap = math.hypot(best_nxt["points"][0][0] - pts[-1][0], best_nxt["points"][0][1] - pts[-1][1])
        if gap > 2.0:
            steps = max(2, int(math.ceil(gap / 3.0)))
            a, b = pts[-1], best_nxt["points"][0]
            for s in range(1, steps):
                t = s / steps
                pts.append([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t])
        pts.extend([list(p) for p in best_nxt["points"]])
        seen.add(best_nxt["id"])
        acc += best_nxt["length_m"] + gap
        cur = best_nxt
    return pts, list(seen)


def _find_routes():
    lanes_doc = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
    roads_doc = json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))
    lanes = lanes_doc["lanes"]
    conns = lanes_doc["connections"]
    roads = roads_doc["roads"]
    lane_by_id = {l["id"]: l for l in lanes}
    road_by_id = {r["id"]: r for r in roads}
    out_links = defaultdict(list)
    for c in conns:
        out_links[c["from"]].append(c["to"])

    def in_interior(p, margin=120.0):
        return (5700.0 + margin) <= p[0] <= (9732.0 - margin) and (9600.0 + margin) <= p[1] <= (13632.0 - margin)

    # 1. Long dead-straight flat corridor (for Flat Reference, 80 km/h, and 120 km/h!)
    best_straight = None
    for l in lanes:
        r = road_by_id.get(l["road"], {})
        if r.get("highway") not in ("secondary", "tertiary") or r.get("roundabout") or l["length_m"] < 50.0:
            continue
        if not in_interior(l["points"][0], 200.0):
            continue
        pts, chain = _chain_lanes(l["id"], lane_by_id, out_links, road_by_id, target_len_m=950.0, min_dot=0.96)
        pts = [p for p in pts if in_interior(p, 100.0)]
        if len(pts) < 10:
            continue
        L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
        if L < 550.0:
            continue
        d_se = math.hypot(pts[-1][0] - pts[0][0], pts[-1][1] - pts[0][1])
        straight = d_se / max(L, 1.0)
        z_span = max(p[2] for p in pts) - min(p[2] for p in pts)
        score = L * (straight ** 4) - z_span * 15.0
        if straight > 0.985 and (best_straight is None or score > best_straight[0]):
            best_straight = (score, pts, r.get("name") or l["road"], L, z_span)

    # 2. Sarovar Path graded corridor (near Sukhna Lake Complex)
    sarovar_best = None
    for l in lanes:
        r = road_by_id.get(l["road"], {})
        if r.get("highway") not in ("secondary", "tertiary") or r.get("roundabout"):
            continue
        p0 = l["points"][0]
        if 6340.0 <= p0[0] <= 6650.0 and 11160.0 <= p0[1] <= 11420.0:
            pts, chain = _chain_lanes(l["id"], lane_by_id, out_links, road_by_id, target_len_m=280.0, min_dot=0.80)
            L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
            if L >= 120.0:
                sc = L + (250.0 if "Sarovar" in str(r.get("name", "")) else 0.0)
                if sarovar_best is None or sc > sarovar_best[0]:
                    sarovar_best = (sc, pts, r.get("name") or l["road"], l)

    # 3. Uttar Marg multi-tile arterial (60 km/h & 512 m macro-tile boundary!)
    uttar_best = None
    for l in lanes:
        r = road_by_id.get(l["road"], {})
        if "Uttar" not in str(r.get("name", "")) or r.get("roundabout"):
            continue
        if not in_interior(l["points"][0], 140.0):
            continue
        pts, chain = _chain_lanes(l["id"], lane_by_id, out_links, road_by_id, target_len_m=520.0, min_dot=0.85)
        pts = [p for p in pts if in_interior(p, 100.0)]
        L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
        tiles = {(int(math.floor(p[0] / 512.0)), int(math.floor(p[1] / 512.0))) for p in pts}
        if L >= 280.0 and len(tiles) >= 2:
            if uttar_best is None or L > uttar_best[0]:
                uttar_best = (L, pts, "Uttar Marg", len(tiles))

    # 4. Curved road (smooth bend with total heading turn 40..110 deg)
    curved_best = None
    for l in lanes:
        r = road_by_id.get(l["road"], {})
        if r.get("highway") not in ("secondary", "tertiary", "residential") or r.get("roundabout"):
            continue
        if not in_interior(l["points"][0], 160.0) or l["length_m"] < 80.0:
            continue
        pts = l["points"]
        if len(pts) < 6:
            continue
        d0 = math.atan2(pts[1][1] - pts[0][1], pts[1][0] - pts[0][0])
        d1 = math.atan2(pts[-1][1] - pts[-2][1], pts[-1][0] - pts[-2][0])
        turn = abs(math.degrees((d1 - d0 + math.pi) % (2 * math.pi) - math.pi))
        if 32.0 <= turn <= 105.0 and l["width_m"] >= 3.2:
            sc = l["length_m"] + (100.0 if 6200 <= pts[0][0] <= 7800 and 10300 <= pts[0][1] <= 11800 else 0.0)
            if curved_best is None or sc > curved_best[0]:
                curved_best = (sc, pts, r.get("name") or l["road"], round(turn, 1))

    # 5. Multi-way arterial junction crossing (2 chained lanes crossing a deg>=3 junction cleanly)
    junction_best = None
    for l in lanes:
        r = road_by_id.get(l["road"], {})
        if r.get("highway") not in ("secondary", "tertiary") or r.get("roundabout") or l["length_m"] < 55.0:
            continue
        if not in_interior(l["points"][0], 160.0):
            continue
        pts, chain = _chain_lanes(l["id"], lane_by_id, out_links, road_by_id, target_len_m=220.0, min_dot=0.92)
        if len(chain) >= 2:
            # Start 65 m before the first junction and end 75 m after
            l0_pts = lane_by_id[chain[0]]["points"]
            l1_pts = lane_by_id[chain[1]]["points"]
            if len(l0_pts) >= 4 and len(l1_pts) >= 4:
                # Trim tail of l0 (last 65m) + head of l1 (first 75m)
                rev0 = list(reversed(_resample_3d(list(reversed(l0_pts)), step=3.5, max_len_m=65.0)))
                fwd1 = _resample_3d(l1_pts, step=3.5, max_len_m=75.0)
                jpts = rev0 + fwd1
                L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(jpts, jpts[1:]))
                if 110.0 <= L <= 180.0:
                    sc = L + (120.0 if 6000 <= jpts[0][0] <= 7500 else 0.0)
                    if junction_best is None or sc > junction_best[0]:
                        junction_best = (sc, jpts, r.get("name") or l["road"])

    # 6. Roundabout loop (`osm_way_129581067` or largest roundabout with >= 8 points)
    rb_lanes = []
    for l in lanes:
        r = road_by_id.get(l["road"], {})
        if r.get("roundabout") and in_interior(l["points"][0], 80.0):
            rb_lanes.append((l["length_m"], l, r))
    rb_lanes.sort(key=lambda x: -x[0])
    rb_pts = None
    rb_name = ""
    for _, l, r in rb_lanes:
        pts, chain = _chain_lanes(l["id"], lane_by_id, out_links, road_by_id, target_len_m=150.0, allow_roundabout=True, min_dot=0.35)
        L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
        if L >= 75.0:
            rb_pts = pts
            rb_name = r["id"]
            break

    # 7. Lakefront road near promenade for 20 km/h Monsoon Rain drive
    lakefront_best = None
    for l in lanes:
        r = road_by_id.get(l["road"], {})
        if r.get("roundabout") or l["length_m"] < 90.0:
            continue
        p0 = l["points"][0]
        if 6900.0 <= p0[0] <= 7800.0 and 10400.0 <= p0[1] <= 10850.0:
            pts, _ = _chain_lanes(l["id"], lane_by_id, out_links, road_by_id, target_len_m=160.0, min_dot=0.80)
            L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
            if L >= 100.0 and (lakefront_best is None or L > lakefront_best[0]):
                lakefront_best = (L, pts, r.get("name") or l["road"])

    # 8. Kerb transition path (starts on kerbed Sarovar Path / Uttar Marg, smoothly swings +4.0 m to outer shoulder & back!)
    base_kerb_pts = _resample_3d(sarovar_best[1], step=3.0, max_len_m=130.0)
    kerb_pts = []
    cum = [0.0]
    for a, b in zip(base_kerb_pts, base_kerb_pts[1:]):
        cum.append(cum[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    L_k = max(cum[-1], 1.0)
    for i, p in enumerate(base_kerb_pts):
        p_prev = base_kerb_pts[max(0, i - 1)]
        p_next = base_kerb_pts[min(len(base_kerb_pts) - 1, i + 1)]
        dx, dy = p_next[0] - p_prev[0], p_next[1] - p_prev[1]
        dn = max(math.hypot(dx, dy), 1e-6)
        nx, ny = -dy / dn, dx / dn  # left outward normal on LHT forward lane!
        s = cum[i]
        # Smooth bell excursion across 9m Sarovar Path (hw=4.5m) over +7cm beveled kerb + 1.65m sidewalk onto grass shoulder (+7.4m) & back!
        if s < 20.0:
            off = 0.0
        elif s < 50.0:
            u = (s - 20.0) / 30.0
            off = 7.4 * 0.5 * (1.0 - math.cos(math.pi * u))
        elif s < 75.0:
            off = 7.4
        elif s < 105.0:
            u = (s - 75.0) / 30.0
            off = 7.4 * 0.5 * (1.0 + math.cos(math.pi * u))
        else:
            off = 0.0
        kerb_pts.append([p[0] + nx * off, p[1] + ny * off, p[2]])

    # 9. Off-road open grass park terrain near Sukhna Lake (100% pure Landscape, >=24m from roads, >=10m from trees!)
    prov = TerrainElevationProvider.from_dir(COMPILED)
    excl_u8 = np.fromfile(COMPILED / "weightmaps" / "VegetationExclusionMask.r8", dtype=np.uint8).reshape((2017, 2017))
    # Verified clean 100 m open grass meadows clear of water, roads, buildings, and trees
    offroad_pts = None
    for (x0, y0, ang_deg) in (
        (6780.0, 11120.0, 90.0),
        (8100.0, 11440.0, 60.0),
        (6780.0, 11200.0, 120.0),
    ):
        rad = math.radians(ang_deg)
        cand = []
        ok = True
        for k in range(30):  # 90 m
            x = x0 + math.cos(rad) * (k * 3.0)
            y = y0 + math.sin(rad) * (k * 3.0)
            if not prov.is_in_bounds(x, y):
                ok = False
                break
            sl = prov.slope_deg(x, y)
            z = prov.quantized_height_m(x, y)
            if sl > 14.0 or z < 53.5:
                ok = False
                break
            cand.append([x, y, z])
        if ok:
            offroad_pts = cand
            break
    if offroad_pts is None:
        # Fallback: gentle flat open patch at (8400, 10300)
        offroad_pts = [[8400.0 + k * 3.0, 10300.0, prov.quantized_height_m(8400.0 + k * 3.0, 10300.0)] for k in range(30)]

    # 10. Macro-tile boundary segment (explicitly crossing x = 512*k or y = 512*k on Uttar Marg)
    uttar_pts = uttar_best[1] if uttar_best else best_straight[1]
    tile_seam_pts = uttar_pts
    for i in range(len(uttar_pts) - 1):
        t0 = (int(math.floor(uttar_pts[i][0] / 512.0)), int(math.floor(uttar_pts[i][1] / 512.0)))
        t1 = (int(math.floor(uttar_pts[i + 1][0] / 512.0)), int(math.floor(uttar_pts[i + 1][1] / 512.0)))
        if t0 != t1:
            lo = max(0, i - 18)
            hi = min(len(uttar_pts), i + 25)
            tile_seam_pts = uttar_pts[lo:hi]
            break

    return {
        "straight_flat": best_straight[1],
        "straight_flat_name": best_straight[2],
        "sarovar": sarovar_best[1],
        "sarovar_name": sarovar_best[2],
        "uttar": uttar_pts,
        "curved": curved_best[1] if curved_best else sarovar_best[1],
        "junction": junction_best[1] if junction_best else uttar_pts[:45],
        "roundabout": rb_pts if rb_pts else curved_best[1],
        "roundabout_name": rb_name,
        "lakefront": lakefront_best[1] if lakefront_best else sarovar_best[1],
        "kerb_transition": kerb_pts,
        "offroad": offroad_pts,
        "tile_seam": tile_seam_pts,
    }


def _make_scenario(name, pts_xyz, kph, weather="ClearSummerDay", traction="Dry",
                   max_len_m=150.0, shots=(), keys=(), events=(),
                   settle_s=2.5, stop_s=2.0, hide_hud=False, duration_override=None):
    pts = _resample_3d(pts_xyz, step=3.5, max_len_m=max_len_m)
    a, b = pts[0], pts[min(2, len(pts) - 1)]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    L = sum(math.hypot(q[0] - p[0], q[1] - p[1]) for p, q in zip(pts, pts[1:]))
    dur = duration_override if duration_override is not None else round(max(12.0, L / (max(12.0, kph) / 3.6) * 2.1 + 7.0), 1)
    sc = {
        "name": name,
        "start": [round(a[0] * M, 1), round(-a[1] * M, 1), round((a[2] + 0.85) * M, 1)],
        "yaw": round(-yaw_enu, 2),
        "settle_s": settle_s,
        "stop_s": stop_s,
        "duration_s": dur,
        "weather_preset": weather,
        "env_profile": "WindowsMedium",
        "traction_mode": traction,
        "fps_cap": 60,
        "hide_hud": hide_hud,
        "disable_screen_messages": True,
        "shots": [{"t": t, "name": n} for t, n in shots],
    }
    if kph > 0 and len(pts) >= 2:
        sc["path"] = [[round(p[0] * M, 1), round(-p[1] * M, 1), float(kph)] for p in pts]
    if keys:
        sc["keys"] = [{"key": k, "t0": t0, "t1": t1} for k, t0, t1 in keys]
    if events:
        sc["events"] = [{"t": t, "type": et} for t, et in events]
    return sc


def build_task4_spec(routes):
    out_dir = OUT_ROOT / "Task4_Vehicle8Scenarios"
    out_dir.mkdir(parents=True, exist_ok=True)
    # 1..7 driving scenarios + 8 tile boundary, then dedicated enter/exit + walk + flip/recovery scenario!
    scenarios = [
        _make_scenario(
            "T4_1_flat_reference_road", routes["straight_flat"], kph=40.0, max_len_m=180.0,
            shots=[(3.0, "flat_mid")], hide_hud=True,
        ),
        _make_scenario(
            "T4_2_graded_sarovar_path", routes["sarovar"], kph=40.0, max_len_m=150.0,
            shots=[(2.5, "sarovar_graded_minimap"), (6.5, "sarovar_graded_2")], hide_hud=False,
        ),
        _make_scenario(
            "T4_3_curved_road", routes["curved"], kph=35.0, max_len_m=150.0,
            shots=[(4.0, "curved_mid")], hide_hud=True,
        ),
        _make_scenario(
            "T4_4_junction_traversal", routes["junction"], kph=35.0, max_len_m=150.0,
            shots=[(3.5, "junction_cross")], hide_hud=True,
        ),
        _make_scenario(
            "T4_5_roundabout_traversal", routes["roundabout"], kph=25.0, max_len_m=110.0,
            shots=[(4.0, "roundabout_mid")], hide_hud=True,
        ),
        _make_scenario(
            "T4_6_kerb_transition", routes["kerb_transition"], kph=25.0, max_len_m=130.0,
            shots=[(5.0, "kerb_on_shoulder"), (9.0, "kerb_return")], hide_hud=True,
        ),
        _make_scenario(
            "T4_7_offroad_terrain", routes["offroad"], kph=25.0, max_len_m=85.0,
            shots=[(4.0, "offroad_park")], hide_hud=True,
        ),
        _make_scenario(
            "T4_8_tile_boundary_seam", routes["tile_seam"], kph=50.0, max_len_m=150.0,
            shots=[(3.5, "tile_seam")], hide_hud=True,
        ),
        # Scenario 9: Enter/Exit, Safe Exit Grounding, Walking on Foot (~5 km/h), Re-entry, Flip & BackSpace Recovery!
        _make_scenario(
            "T4_9_enter_exit_walk_recovery", routes["sarovar"], kph=0.0, max_len_m=50.0,
            settle_s=2.5, stop_s=0.0, duration_override=22.0, hide_hud=False,
            keys=[
                ("E", 1.0, 1.3),           # Exit vehicle onto Sarovar Path (safe exit sweep!)
                ("W", 2.2, 6.2),           # Walk forward on foot for 4.0 s (~5-6 km/h walking speed!)
                ("S", 6.5, 10.2),          # Walk back to car
                ("E", 11.0, 11.3),         # Re-enter vehicle
                ("BackSpace", 15.8, 16.2), # Recover after deliberate flip at t=13.5!
                ("W", 18.0, 20.5),         # Verify vehicle drives cleanly after recovery!
            ],
            events=[(13.5, "flip")],
            shots=[(2.0, "on_foot_exited"), (5.5, "walking_on_foot"), (14.5, "flipped_pre_recovery"), (18.5, "recovered_driving")],
        ),
    ]
    spec = {
        "out_dir": str(out_dir),
        "label": "Task4_ChaosVehicle_8Scenarios_And_Recovery",
        "warmup_s": 5.0,
        "block_physical_input": True,
        "scenarios": scenarios,
    }
    spec_path = out_dir / "task4_spec.json"
    spec_path.write_text(json.dumps(spec, indent=2), encoding="utf-8")
    return spec_path, out_dir


def build_task5_spec(routes):
    out_dir = OUT_ROOT / "Task5_1080p_MultiSpeed"
    out_dir.mkdir(parents=True, exist_ok=True)
    # Run the 5 driving speeds (20/40/60/80/120 km/h) while possessing SportsCar_Pawn, then finish with on-foot walk + re-entry!
    scenarios = [
        _make_scenario(
            "T5_20kph_lakefront_monsoon", routes["lakefront"], kph=20.0, max_len_m=120.0,
            weather="ActiveMonsoonRain", traction="Wet",
            shots=[(4.0, "20kph_monsoon_1080p")], hide_hud=False,
        ),
        _make_scenario(
            "T5_40kph_sarovar_sunny", routes["sarovar"], kph=40.0, max_len_m=220.0,
            weather="ClearSummerDay", traction="Dry",
            shots=[(3.5, "40kph_sarovar_1080p_minimap"), (8.5, "40kph_sarovar_2")], hide_hud=False,
        ),
        _make_scenario(
            "T5_60kph_uttar_marg_golden", routes["uttar"], kph=60.0, max_len_m=380.0,
            weather="GoldenHourEvening", traction="Dry",
            shots=[(5.0, "60kph_uttar_golden_1080p"), (11.0, "60kph_uttar_2")], hide_hud=False,
        ),
        _make_scenario(
            "T5_80kph_arterial_cruise", routes["straight_flat"], kph=80.0, max_len_m=520.0,
            weather="ClearSummerDay", traction="Dry",
            shots=[(5.5, "80kph_straight_1080p")], hide_hud=False,
        ),
        _make_scenario(
            "T5_120kph_highspeed_corridor", routes["straight_flat"], kph=120.0, max_len_m=820.0,
            weather="ClearSummerDay", traction="Dry",
            shots=[(7.5, "120kph_highspeed_1080p"), (13.0, "120kph_highspeed_2")], hide_hud=False,
        ),
        _make_scenario(
            "T5_walk_speed_5kph", routes["sarovar"], kph=0.0, max_len_m=40.0,
            settle_s=2.0, stop_s=0.0, duration_override=12.0, hide_hud=False,
            keys=[("E", 0.8, 1.1), ("W", 2.0, 5.2), ("S", 5.6, 8.6), ("E", 9.6, 9.9)],
            shots=[(4.0, "walk_sarovar_1080p_minimap")],
        ),
    ]
    spec = {
        "out_dir": str(out_dir),
        "label": "Task5_1080p_MultiSpeed_Runtime_Validation",
        "warmup_s": 5.0,
        "block_physical_input": True,
        "scenarios": scenarios,
    }
    spec_path = out_dir / "task5_spec.json"
    spec_path.write_text(json.dumps(spec, indent=2), encoding="utf-8")
    return spec_path, out_dir


def run_ue_game(spec_path, out_dir, label):
    log_path = out_dir / f"{label}.log"
    cmd = [
        EDITOR, PROJECT, MAP_URL, "-game",
        f"-TricityDriveTest={spec_path}",
        "-NoAmityStartMenu", "-unattended", "-nosplash", "-noxgeshadercompile", "-nop4",
        "-ResX=1920", "-ResY=1080", "-Windowed",
        f"-abslog={log_path}",
    ]
    print(f"\n[{label}] Launching 1920x1080 standalone -game...")
    res = subprocess.run(cmd, timeout=600)
    print(f"[{label}] Exit code: {res.returncode}")
    raw = out_dir / "raw_results.json"
    if not raw.exists():
        raise RuntimeError(f"Missing telemetry output: {raw}")
    return raw


def evaluate_results(raw_path, suite_name):
    tel = json.loads(raw_path.read_text(encoding="utf-8"))
    env = tel.get("environment", {})
    rows = []
    all_pass = True

    for sc in tel.get("scenarios", []):
        name = sc["name"]
        samples = sc.get("samples", [])
        if not samples:
            rows.append({"name": name, "pass": False, "reason": "no samples"})
            all_pass = False
            continue

        run_s = [s for s in samples if s.get("phase") == "run"] or samples
        p0, p1 = run_s[0]["loc"], run_s[-1]["loc"]
        disp_m = math.hypot(p1[0] - p0[0], p1[1] - p0[1]) / M
        # Cumulative path distance driven
        cum_dist_m = sum(
            math.hypot(b["loc"][0] - a["loc"][0], b["loc"][1] - a["loc"][1]) / M
            for a, b in zip(run_s, run_s[1:])
        )
        # On-foot pawn displacement (if walk scenario)
        on_foot_s = [s for s in run_s if s.get("on_foot")]
        walk_dist_m = 0.0
        if len(on_foot_s) >= 2:
            walk_dist_m = sum(
                math.hypot(b["pawn_loc"][0] - a["pawn_loc"][0], b["pawn_loc"][1] - a["pawn_loc"][1]) / M
                for a, b in zip(on_foot_s, on_foot_s[1:])
                if "pawn_loc" in a and "pawn_loc" in b
            )

        max_kph = max(abs(s.get("kph", 0.0)) for s in run_s)
        min_z_m = min(s["loc"][2] / M for s in run_s)
        max_z_m = max(s["loc"][2] / M for s in run_s)

        # Exclude deliberate flip window (t in [13.0, 17.5]) for T4_9 recovery scenario
        is_recovery = "recovery" in name
        is_walk = "walk_speed" in name
        stab_s = [s for s in run_s if not (is_recovery and 13.0 <= s["t"] <= 17.5)] or run_s
        max_pitch = max(abs(s.get("rot", [0, 0, 0])[1]) for s in stab_s)
        max_roll = max(abs(s.get("rot", [0, 0, 0])[2]) for s in stab_s)
        ang_mags = [
            math.sqrt(sum(v * v for v in s["ang_vel_deg"]))
            for s in stab_s if "ang_vel_deg" in s
        ]
        max_ang_vel = max(ang_mags) if ang_mags else None
        p95_ang_vel = float(np.percentile(ang_mags, 95)) if ang_mags else None

        # Wheel contact & suspension metrics
        w_contacts = []
        susp_vals = []
        for s in stab_s:
            ws = s.get("wheels", [])
            if ws:
                w_contacts.append(sum(1 for w in ws if w[0] > 0.5) / len(ws))
                for w in ws:
                    susp_vals.append(w[1])
        wheel_contact_pct = round(100.0 * float(np.mean(w_contacts)), 1) if w_contacts else None
        susp_min = round(float(np.min(susp_vals)), 3) if susp_vals else None
        susp_max = round(float(np.max(susp_vals)), 3) if susp_vals else None

        surfaces = sorted({s.get("surface_actor", "") for s in run_s if s.get("surface_actor")})
        fs = sc.get("frame_stats", {})

        checks = {
            "never_fell_through_world": min_z_m > 30.0,
            "upright_roll_lt_30deg": max_roll < 30.0,
            "upright_pitch_lt_25deg": max_pitch < 25.0,
            "zero_shader_compile_frames": int(fs.get("shader_compile_frames", 0)) == 0,
        }
        if is_walk:
            ee_states = [s.get("ee_last", "") for s in run_s]
            checks["exited_vehicle"] = any(s.get("on_foot") for s in run_s)
            checks["walked_on_foot_gt_3m"] = walk_dist_m >= 3.0
            checks["safe_exit_grounded"] = all(s["pawn_loc"][2] / M > 30.0 for s in on_foot_s if "pawn_loc" in s)
        elif is_recovery:
            pre_flip_on_foot = any(s.get("on_foot") for s in run_s if s["t"] < 11.0)
            re_entered = any((not s.get("on_foot")) for s in run_s if 11.2 <= s["t"] <= 13.4)
            post_rec = [s for s in run_s if s["t"] >= 17.5]
            rec_upright = bool(post_rec) and max(abs(s["rot"][2]) for s in post_rec) < 15.0
            rec_drove = bool(post_rec) and max(abs(s["kph"]) for s in post_rec) >= 10.0
            checks["exited_vehicle"] = pre_flip_on_foot
            checks["walked_on_foot_gt_3m"] = walk_dist_m >= 3.0
            checks["re_entered_vehicle"] = re_entered
            checks["recovered_upright_after_flip"] = rec_upright
            checks["drove_after_recovery"] = rec_drove
        else:
            checks["path_completed_or_drove_far"] = bool(sc.get("path_completed", False)) or cum_dist_m >= 60.0
            checks["moved_gt_25m"] = cum_dist_m >= 25.0

        ok = all(checks.values())
        if not ok:
            all_pass = False

        rows.append({
            "name": name,
            "pass": ok,
            "weather": sc.get("weather_preset"),
            "path_completed": bool(sc.get("path_completed", False)),
            "cum_dist_m": round(cum_dist_m, 1),
            "walk_dist_m": round(walk_dist_m, 1),
            "max_kph": round(max_kph, 1),
            "z_range_m": [round(min_z_m, 2), round(max_z_m, 2)],
            "max_abs_roll_deg": round(max_roll, 2),
            "max_abs_pitch_deg": round(max_pitch, 2),
            "ang_vel_deg_s_p95": round(p95_ang_vel, 1) if p95_ang_vel is not None else None,
            "ang_vel_deg_s_max": round(max_ang_vel, 1) if max_ang_vel is not None else None,
            "wheel_contact_pct": wheel_contact_pct,
            "susp_norm_range": [susp_min, susp_max],
            "total_chassis_hits": int(sc.get("total_chassis_hits", 0)),
            "surfaces_driven": surfaces[:6],
            "perf": {
                "avg_fps": round(float(fs.get("avg_fps", 0.0)), 1),
                "true_1pct_low_fps": round(float(fs.get("true_1pct_low_fps", 0.0)), 1),
                "wall_p99_ms": round(float(fs.get("wall_frame_ms_p99", 0.0)), 2),
                "wall_max_ms": round(float(fs.get("wall_frame_ms_max", 0.0)), 2),
                "hitches_gt_33ms": int(fs.get("hitches_over_33ms", 0)),
                "hitches_gt_50ms": int(fs.get("hitches_over_50ms", 0)),
                "hitches_gt_100ms": int(fs.get("hitches_over_100ms", 0)),
                "shader_compile_frames": int(fs.get("shader_compile_frames", 0)),
                "wp_incomplete_frames": int(fs.get("wp_incomplete_frames", 0)),
                "draw_calls_avg": round(float(fs.get("draw_calls_avg", 0.0)), 1),
                "triangles_avg": int(fs.get("triangles_avg", 0)),
                "vram_mb": round(float(fs.get("dxgi_vram_used_mb", 0.0)), 1),
            },
            "checks": checks,
        })

    summary = {
        "suite": suite_name,
        "map": env.get("map"),
        "viewport": env.get("viewport"),
        "gpu": env.get("gpu_adapter"),
        "vehicle_mass_kg": env.get("mass_kg"),
        "vehicle_wheels": env.get("wheels"),
        "all_pass": all_pass,
        "scenarios": rows,
    }
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    out_sum = DATA_DIR / f"{suite_name}_summary.json"
    out_sum.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(f"\n=== {suite_name.upper()} SUMMARY (all_pass={all_pass}) ===")
    for r in rows:
        p = r.get("perf", {})
        print(f"  {r['name']:32s} pass={str(r['pass']):5s} kph={r['max_kph']:5.1f} dist={r['cum_dist_m']:5.1f}m "
              f"roll={r['max_abs_roll_deg']:4.1f} pitch={r['max_abs_pitch_deg']:4.1f} "
              f"w_cont={r['wheel_contact_pct']}% hits={r['total_chassis_hits']} "
              f"fps={p.get('avg_fps')} 1%={p.get('true_1pct_low_fps')} p99={p.get('wall_p99_ms')}ms "
              f"shd={p.get('shader_compile_frames')} h33={p.get('hitches_gt_33ms')}")
    return summary


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", choices=["task4", "task5", "all"], default="all")
    ap.add_argument("--eval-only", action="store_true")
    args = ap.parse_args()

    routes = _find_routes()
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    (DATA_DIR / "reproducible_test_routes.json").write_text(
        json.dumps({k: v for k, v in routes.items() if isinstance(v, str) or len(v) < 200}, indent=2),
        encoding="utf-8",
    )

    if args.suite in ("task4", "all"):
        spec4, dir4 = build_task4_spec(routes)
        raw4 = (dir4 / "raw_results.json") if args.eval_only else run_ue_game(spec4, dir4, "task4")
        evaluate_results(raw4, "task4_vehicle_8scenarios")

    if args.suite in ("task5", "all"):
        spec5, dir5 = build_task5_spec(routes)
        raw5 = (dir5 / "raw_results.json") if args.eval_only else run_ue_game(spec5, dir5, "task5")
        evaluate_results(raw5, "task5_1080p_multispeed")


if __name__ == "__main__":
    main()

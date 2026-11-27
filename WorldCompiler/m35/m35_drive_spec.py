"""Build the harness drive spec (TricityDriveTest vehicle path-follower) from the verified M35 route.
    python m35_drive_spec.py <dir> <label> <kph> [forward|reverse]   ->  <dir>/spec.json
reverse = Sukhna -> 82A on m35_reverse_route.json (one-way-legal), spawned with -TricityM35Start=SukhnaLake.
Path points are Unreal cm [x, y, target_kph]: ENU (x, y) -> (x*100, -y*100). Densified to 10 m; 30 km/h for the final 400 m,
10 km/h onto the arrival pad. The car is the GameMode's default pawn at the M35 PlayerStart (use_player_start).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROUTE = os.path.join(os.path.dirname(HERE), "WorldData", "Compiled_v3_corridor", "route_m31_verified.json")


def main(out_dir, label, kph, direction="forward"):
    sel = json.load(open(os.path.join(HERE, "m35_selection.json"), encoding="utf-8"))
    if direction == "reverse":
        r = json.load(open(os.path.join(HERE, "m35_reverse_route.json"), encoding="utf-8"))
        wps = [w[:2] for w in r["waypoints_enu_xyz"]]
        pad_key, name, dest, start, goal = "reverse_arrival_pad", "M35_SukhnaLake_to_Amity82A", "DEST_AMITY_82A", sel["reverse_start"]["enu_m"], sel["start"]["enu_m"]
    else:
        r = json.load(open(ROUTE, encoding="utf-8-sig"))
        wps = [w[:2] for w in r["waypoints_enu_m"]]
        pad_key, name, dest, start, goal = "arrival_pad", "M35_Amity82A_to_SukhnaLake", "DEST_SUKHNA_PARKING", sel["start"]["enu_m"], sel["goal"]["enu_m"]
    pts = []
    for a, b in zip(wps, wps[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        n = max(1, int(L // 10.0))
        for i in range(n):
            t = i / n
            pts.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    pad = sel[pad_key]["center_enu_m"]
    pts.append(tuple(wps[-1]))
    if math.hypot(pad[0] - wps[-1][0], pad[1] - wps[-1][1]) > 1.0:
        pts.append(tuple(pad))
    total = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
    # curve speed limits at route vertices (turn angle -> km/h), applied 40 m before through 15 m after the vertex
    caps, run_w = [], 0.0
    for k in range(1, len(wps) - 1):
        run_w += math.hypot(wps[k][0] - wps[k - 1][0], wps[k][1] - wps[k - 1][1])
        h1 = math.atan2(wps[k][1] - wps[k - 1][1], wps[k][0] - wps[k - 1][0])
        h2 = math.atan2(wps[k + 1][1] - wps[k][1], wps[k + 1][0] - wps[k][0])
        th = abs(math.degrees((h2 - h1 + math.pi) % (2 * math.pi) - math.pi))
        cap = kph if th < 15 else (30.0 if th < 45 else (20.0 if th < 90 else 12.0))
        if cap < kph:
            caps.append((run_w, cap))
    path, run = [], 0.0
    for i, p in enumerate(pts):
        if i:
            run += math.hypot(p[0] - pts[i - 1][0], p[1] - pts[i - 1][1])
        rem = total - run
        v = kph if rem > 400 else (30.0 if rem > 25 else 10.0)
        for at, cap in caps:
            if at - 40.0 <= run <= at + 15.0:
                v = min(v, cap)
        path.append([round(p[0] * 100.0, 1), round(-p[1] * 100.0, 1), v])
    est_s = sum(math.hypot(b[0] - a[0], b[1] - a[1]) / (max(8.0, q[2]) / 3.6) for a, b, q in zip(pts, pts[1:], path)) * 1.25 + 120
    sc = {"name": name, "use_player_start": True, "settle_s": 8.0, "duration_s": round(est_s, 0), "stop_s": 8.0,
          "fps_cap": 0, "hide_hud": False, "path": path,
          "console_cmds": ["TricitySelectDest " + dest],
          "shots": [{"t": float(t), "name": "M35_%04ds" % t} for t in range(5, int(est_s), 120)]}
    spec = {"label": label, "warmup_s": 15.0, "block_physical_input": True, "out_dir": os.path.join(out_dir, "out").replace("\\", "/"),
            "scenarios": [sc], "meta": {"route_length_m": round(total, 1), "path_points": len(path), "target_kph": kph,
                                       "start_enu_m": start, "goal_enu_m": goal,
                                       "direction": direction}}
    os.makedirs(out_dir, exist_ok=True)
    json.dump(spec, open(os.path.join(out_dir, "spec.json"), "w"), indent=1)
    print("spec", out_dir, "points", len(path), "length_m", round(total, 1), "duration_s", sc["duration_s"])


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4] if len(sys.argv) > 4 else "forward")

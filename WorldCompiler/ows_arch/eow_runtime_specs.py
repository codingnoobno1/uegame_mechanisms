"""Runtime test specs for the EOW lab (UTricityDriveTestSubsystem; works in the packaged game). Offline; writes JSON only.

  .venv/Scripts/python.exe ows_arch/eow_runtime_specs.py <run_dir> [views|walk|all]
spec_views.json : fixed cameras inside/at the PG (doorway, ground corridor, 3 largest first-floor rooms) - patch/lighting evidence
spec_walk.json  : W1 walk into the PG from outside its gate and on into the corridor (entry), then walk back out (exit)
The lab places the PG at its registry transform, so the pilot coordinates apply (ows_tests.door / ue).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ows_tests as T  # noqa: E402

REG = os.path.join(os.path.dirname(HERE), "design", "EvolvableOpenWorld", "registry")
BID = "ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7"


def contract():
    return json.load(open(os.path.join(REG, "aperture_contracts", BID + ".json"), encoding="utf-8"))


def room_views(c, floor_index=1, n=3):
    cx, cy = c["local_origin"]["centroid_enu_m"]
    fl = next(f for f in c["floors"] if f["index"] == floor_index)
    out = []
    for r in sorted(fl["rooms"], key=lambda r: -r["area_m2"])[:n]:
        pts = r["polygon"]
        mx, my = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
        far = max(pts, key=lambda p: math.dist(p, (mx, my)))
        lx, ly = mx + 0.6 * (far[0] - mx), my + 0.6 * (far[1] - my)
        tx, ty = mx - 0.6 * (far[0] - mx), my - 0.6 * (far[1] - my)
        z = fl["z_floor_m"] + 1.6
        out.append({"name": "room_%s" % r["room_id"].split("/", 1)[1].replace("/", "_"), "loc": T.ue(cx + lx, cy + ly, z),
                    "look_at": T.ue(cx + tx, cy + ty, z - 0.5), "fov": 80.0, "settle_s": 4.0, "measure_s": 2.0,
                    "_meta": {"room_id": r["room_id"], "area_m2": r["area_m2"]}})
    return out


def views():
    rec = T.by[BID]
    mid, n = T.door(rec)
    z = 1.6 + 0.45
    v = [{"name": "pg_doorway_from_street", "loc": T.ue(mid[0] + n[0] * 4.0, mid[1] + n[1] * 4.0, 1.7),
          "look_at": T.ue(mid[0] - n[0] * 3.0, mid[1] - n[1] * 3.0, 1.4), "fov": 70.0, "settle_s": 5.0, "measure_s": 2.0},
         {"name": "pg_ground_corridor", "loc": T.ue(mid[0] - n[0] * 1.0, mid[1] - n[1] * 1.0, z),
          "look_at": T.ue(mid[0] - n[0] * 8.0, mid[1] - n[1] * 8.0, z - 0.2), "fov": 80.0, "settle_s": 4.0, "measure_s": 2.0}]
    return v + room_views(contract())


def walk():
    w = [s for s in T.walk() if s["building_id"] == BID]
    for s in w:
        s["name"] = "W1_enter_pg"
    if w:   # exit: start inside the corridor, face out, walk back through the door and gate
        rec = T.by[BID]
        p, n = T.door(rec)
        sx, sy = p[0] - n[0] * 4.0, p[1] - n[1] * 4.0
        w.append({"name": "W2_exit_pg", "building_id": BID, "use_player_start": False, "start": T.ue(sx, sy, 1.2),
                  "yaw": T.yaw_of((sx, sy), (p[0] + n[0] * 10, p[1] + n[1] * 10)), "settle_s": 3.0, "duration_s": 14.0, "stop_s": 1.0,
                  "fps_cap": 0, "hide_hud": True, "keys": [{"key": "W", "t0": 1.0, "t1": 8.0}],
                  "shots": [{"t": 1.5, "name": "W2_exit_pg_inside"}, {"t": 5.0, "name": "W2_exit_pg_doorway"}, {"t": 10.0, "name": "W2_exit_pg_outside"}]})
    return w


if __name__ == "__main__":
    run = sys.argv[1]
    what = sys.argv[2] if len(sys.argv) > 2 else "all"
    os.makedirs(run, exist_ok=True)
    if what in ("views", "all"):
        json.dump({"label": "eow_views", "out_dir": run.replace("\\", "/") + "/views", "warmup_s": 6.0, "probe_only": True,
                   "block_physical_input": True, "views": views(), "scenarios": []}, open(os.path.join(run, "spec_views.json"), "w"), indent=1)
    if what in ("walk", "all"):
        json.dump({"label": "eow_walk", "out_dir": run.replace("\\", "/") + "/walk", "warmup_s": 6.0, "block_physical_input": True,
                   "scenarios": walk()}, open(os.path.join(run, "spec_walk.json"), "w"), indent=1)
    print("specs written to", run)

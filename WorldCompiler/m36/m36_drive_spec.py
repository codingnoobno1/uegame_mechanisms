"""M3.6 TricityDriveTest specs (physical input blocked; the harness drives the car along the path).
    python -I m36_drive_spec.py <out_dir> drives   -> 30/60/100 km/h NE-bound and 60 km/h SW-bound, across both v3->v4 and v4->v3 seams
    python -I m36_drive_spec.py <out_dir> video    -> one 60 km/h NE pass with a frame shot every 0.2 s (encoded to MP4 afterwards)
    python -I m36_drive_spec.py <out_dir> views    -> probe-only camera views from pilot_plan.json (same coordinates on any map)
"""
import json
import math
import os
import sys
from pathlib import Path

WC = Path(__file__).resolve().parents[1]
PLAN = json.loads((WC / "WorldData/M36/pilot_plan.json").read_text(encoding="utf-8"))


def ue(p):
    return [round(p[0] * 100.0, 1), round(-p[1] * 100.0, 1)]


def scenario(name, pts, kph, shots_every=None, first_shot=3.0, duration=None):
    length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
    est = duration or (length / (kph / 3.6) * 1.35 + 22)
    (x0, y0, z0), (x1, y1, _) = pts[0], pts[2]
    yaw = -math.degrees(math.atan2(y1 - y0, x1 - x0))
    sc = {"name": name, "use_player_start": False, "start": ue(pts[0]) + [round((z0 + 1.5) * 100.0, 1)], "yaw": round(yaw, 2),
          "settle_s": 6.0, "duration_s": round(est), "stop_s": 4.0, "fps_cap": 0, "hide_hud": False,
          "path": [ue(p) + [kph] for p in pts]}
    if shots_every:
        t, shots = first_shot, []
        while t < est - 4:
            shots.append({"t": round(t, 2), "name": "%s_%05d" % (name, int(round(t * 100)))}); t += shots_every
        sc["shots"] = shots
    return sc, round(length, 1)


def main():
    out, kind = sys.argv[1], sys.argv[2]
    P = PLAN["drive_paths_local"]
    spec = {"label": "m36_" + kind, "warmup_s": 20.0, "block_physical_input": True, "out_dir": os.path.join(out, "out").replace("\\", "/"), "scenarios": [], "meta": {}}
    if kind == "drives":
        for k in (30, 60, 100):
            sc, L = scenario("ne_%03d" % k, P["A_NE"], float(k), shots_every=4.0); spec["scenarios"].append(sc); spec["meta"]["ne_%03d_m" % k] = L
        sc, L = scenario("sw_060", P["B_SW"], 60.0, shots_every=4.0); spec["scenarios"].append(sc); spec["meta"]["sw_060_m"] = L
    elif kind == "video":
        # each frame grab stalls the game ~0.3 s (wall clock), so the run needs far longer than real time; playback fps is
        # derived afterwards from the distance driven per frame (m36_video_fps in the report)
        sc, L = scenario("video_ne_060", P["A_NE"], 60.0, shots_every=0.5, first_shot=2.0, duration=230.0); spec["scenarios"].append(sc); spec["meta"]["video_m"] = L
    elif kind == "lab_views":
        spec["probe_only"] = True
        V4 = WC / "WorldData/Compiled_v4_highway"

        def lane(seg, lid):
            return next(l for l in json.loads((V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"] if l["lane_id"].endswith(lid))["centreline"]

        def at(cl, s_m):
            acc = 0.0
            for a, b in zip(cl, cl[1:]):
                L = math.hypot(b[0] - a[0], b[1] - a[1])
                if acc + L >= s_m:
                    f = (s_m - acc) / L
                    return [a[k] + (b[k] - a[k]) * f for k in range(3)], ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
                acc += L
            return list(cl[-1]), (1.0, 0.0)

        def U(p):
            return [round(p[0] * 100, 1), round(-p[1] * 100, 1), round(p[2] * 100, 1)]
        views = []
        for seg, s_eye, s_look, nm in (("LAB_STRAIGHT", 60.0, 130.0, "lab_straight_lane_width_transition"), ("LAB_DIAGONAL", 40.0, 120.0, "lab_diagonal_grade3"),
                                       ("LAB_CURVE", 30.0, 90.0, "lab_curve_r120")):
            cl = lane(seg, "_A_K0")
            (p, tg), (q, _) = at(cl, s_eye), at(cl, s_look)
            views.append({"name": nm + "_driver", "loc": U((p[0], p[1], p[2] + 1.25)), "look_at": U((q[0], q[1], q[2] + 1.0)), "fov": 70, "settle_s": 6.0, "measure_s": 3.0,
                          "console_cmds": ["tricity.time 13.5", "tricity.wetness 0 0"]})
            m, _ = at(cl, (s_eye + s_look) / 2)
            views.append({"name": nm + "_top", "loc": U((m[0] - tg[1] * 6, m[1] + tg[0] * 6, m[2] + 160)), "look_at": U((m[0] - tg[1] * 6 + 0.3, m[1] + tg[0] * 6, m[2])),
                          "fov": 40, "settle_s": 4.0, "measure_s": 2.0, "console_cmds": ["tricity.time 13.5", "tricity.wetness 0 0"]})
        views.append({"name": "lab_overview", "loc": U((-60.0, -90.0, 140.0)), "look_at": U((90.0, 150.0, 0.0)), "fov": 60, "settle_s": 4.0, "measure_s": 2.0,
                      "console_cmds": ["tricity.time 13.5", "tricity.wetness 0 0"]})
        spec["views"] = views
    elif kind == "views":
        spec["probe_only"] = True
        views = []
        for v in PLAN["views"]:
            v = dict(v)
            if v["name"].startswith("night"):
                v["console_cmds"] = ["tricity.wetness 0 0", "tricity.time 21.0"]
            elif v["name"].startswith("wet"):
                v["console_cmds"] = ["tricity.time 13.5", "tricity.weather ActiveMonsoonRain 0", "tricity.wetness 1.0 0.6"]
            else:                                   # same daylight for every day view on every map (needs the environment director)
                v["console_cmds"] = ["tricity.time 13.5", "tricity.wetness 0 0"]
            views.append(v)
        spec["views"] = views
    else:
        raise SystemExit("kind must be drives|video|views")
    os.makedirs(out, exist_ok=True)
    (Path(out) / "spec.json").write_text(json.dumps(spec, indent=1), encoding="utf-8")
    print(json.dumps({"scenarios": [s["name"] for s in spec["scenarios"]], "views": [v["name"] for v in spec.get("views", [])], "meta": spec["meta"]}))


if __name__ == "__main__":
    main()

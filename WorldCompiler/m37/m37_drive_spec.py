"""M3.7 TricityDriveTest specs (PREPARED, NOT RUN without the user's OK; physical input is blocked by the harness).
    python -I m37/m37_drive_spec.py <out_dir> drives   -> corridor kerbside lane, NE 30/60/100 km/h (W1 -> kept junction -> W2), SW 60 km/h;
                                                          shots only every 8 s (frame-time stats exclude screenshot frames)
    python -I m37/m37_drive_spec.py <out_dir> perf     -> probe-only static views, 10 s measurement each, NO screenshots
Paths come from the compiled lanes (W1 and W2 kerbside lanes joined straight across the legacy junction, sampled on the v3 surface z)."""
import json, math, os, sys
from pathlib import Path
WC = Path(__file__).resolve().parents[1]
V4 = WC / "WorldData/M37/Compiled_v4"

def lane(seg, suf):
    return next(l for l in json.loads((V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"] if l["lane_id"].endswith(suf))["centreline"]

def ue(p): return [round(p[0] * 100.0, 1), round(-p[1] * 100.0, 1)]

def scenario(name, pts, kph, shots_every=None):
    L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
    est = L / (kph / 3.6) * 1.35 + 22
    (x0, y0, z0), (x1, y1, _) = pts[0], pts[2]
    sc = {"name": name, "use_player_start": False, "start": ue(pts[0]) + [round((z0 + 1.5) * 100.0, 1)], "yaw": round(-math.degrees(math.atan2(y1 - y0, x1 - x0)), 2),
          "settle_s": 6.0, "duration_s": round(est), "stop_s": 4.0, "fps_cap": 0, "hide_hud": False, "path": [ue(p) + [kph] for p in pts]}
    if shots_every:
        sc["shots"] = [{"t": round(t, 1), "name": "%s_%05d" % (name, int(t * 100))} for t in [6 + shots_every * k for k in range(int((est - 10) / shots_every))]]
    return sc, round(L, 1)

def main():
    out, kind = sys.argv[1], sys.argv[2]
    spec = {"label": "m37_" + kind, "warmup_s": 20.0, "block_physical_input": True, "out_dir": os.path.join(out, "out").replace("\\", "/"), "scenarios": [], "meta": {}}
    A = lane("PURV_M37_S", "_A_K0") + lane("PURV_M37_N", "_A_K0")
    B = lane("PURV_M37_N", "_B_K0") + lane("PURV_M37_S", "_B_K0")
    if kind == "drives":
        for k in (30, 60, 100):
            sc, L = scenario("ne_%03d" % k, A, float(k), shots_every=8.0); spec["scenarios"].append(sc); spec["meta"]["ne_m"] = L
        sc, L = scenario("sw_060", B, 60.0, shots_every=8.0); spec["scenarios"].append(sc); spec["meta"]["sw_m"] = L
    elif kind == "perf":
        spec["probe_only"] = True
        vs = json.loads((WC / "WorldData/M37/corridor/views.json").read_text(encoding="utf-8"))["views"]
        spec["views"] = [dict(v, settle_s=8.0, measure_s=10.0, no_screenshot=True,
                              console_cmds=(["tricity.time 21.0"] if v["preset"] == "night" else ["tricity.time 13.5", "tricity.wetness 0 0"]))
                         for v in vs if v["name"][:2] in ("01", "02", "07", "09", "11", "14", "20", "21")]
    os.makedirs(out, exist_ok=True)
    (Path(out) / "spec.json").write_text(json.dumps(spec, indent=1), encoding="utf-8")
    print(json.dumps({"scenarios": [s["name"] for s in spec["scenarios"]], "views": [v["name"] for v in spec.get("views", [])], "meta": spec["meta"]}))

if __name__ == "__main__":
    main()

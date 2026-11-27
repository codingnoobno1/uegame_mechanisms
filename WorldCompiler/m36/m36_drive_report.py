"""Summarise TricityDriveTest drive results for the M3.6 pilot: speed held, seam behaviour, wheel contact, hitches.
    python -I m36_drive_report.py <harness_out_dir> -> <dir>/drive_summary.json
Seams = the v4 interfaces (v3 -> v4 and v4 -> v3) from WorldData/Compiled_v4_highway/PURV_MARG_PILOT_A/interfaces.json.
"""
import json
import math
import sys
from pathlib import Path

WC = Path(__file__).resolve().parents[1]
IF = json.loads((WC / "WorldData/Compiled_v4_highway/PURV_MARG_PILOT_A/interfaces.json").read_text(encoding="utf-8"))["interfaces"]
SEAMS = [(i["interface_id"], i["position"][0], i["position"][1]) for i in IF]


def main():
    d = Path(sys.argv[1])
    raw = json.loads((d / "raw_results.json").read_text(encoding="utf-8"))
    out = {"schema": "m36-drive-summary-v1", "scenarios": []}
    for s in raw["scenarios"]:
        run = [x for x in s.get("samples", []) if x.get("phase") == "run"]
        target = float(s["name"].split("_")[-1])
        kph = [x["kph"] for x in run]
        cruise = [k for k in kph[len(kph) // 4: 3 * len(kph) // 4]] if kph else []
        seam = {}
        for sid, sx, sy in SEAMS:
            near = []
            for x in run:
                ex, ny = x["loc"][0] / 100.0, -x["loc"][1] / 100.0
                if math.hypot(ex - sx, ny - sy) < 12.0:
                    near.append(x)
            if near:
                vz = [abs(x["vel"][2]) / 100.0 for x in near]
                wc = [sum(1 for w in x.get("wheels", []) if w and w[0]) for x in near]
                seam[sid] = {"samples": len(near), "max_abs_vz_mps": round(max(vz), 3), "min_wheels_in_contact": min(wc) if wc else None,
                             "kph_at_seam": round(near[len(near) // 2]["kph"], 1)}
        vz_all = [abs(x["vel"][2]) / 100.0 for x in run]
        imax = max(range(len(run)), key=lambda i: vz_all[i]) if run else None
        where = None
        if imax is not None:
            x = run[imax]; ex, ny = x["loc"][0] / 100.0, -x["loc"][1] / 100.0
            sid, dd = min(((sid_, math.hypot(ex - sx, ny - sy)) for sid_, sx, sy in SEAMS), key=lambda q: q[1])
            where = {"t": round(x["t"], 2), "kph": round(x["kph"], 1), "nearest_seam": sid, "dist_to_seam_m": round(dd, 1), "surface_actor": x.get("surface_actor")}
        wheels_min = min((sum(1 for w in x.get("wheels", []) if w and w[0]) for x in run), default=None)
        hitches = s.get("hitch_events", [])
        out["scenarios"].append({
            "name": s["name"], "target_kph": target, "path_completed": s.get("path_completed"), "duration_s": round(s.get("path_done_t", 0), 1),
            "kph_max": round(max(kph), 1) if kph else None, "kph_cruise_mean": round(sum(cruise) / len(cruise), 1) if cruise else None,
            "chassis_hits": s.get("total_chassis_hits"), "collision_events": len(s.get("collision_events", [])),
            "max_abs_vz_mps_whole_run": round(max(vz_all), 3) if vz_all else None, "max_vz_where": where, "min_wheels_in_contact_run": wheels_min, "seams": seam,
            "hitches_total": len(hitches), "hitches_not_screenshot": sum(1 for h in hitches if not h.get("during_screenshot")),
            "frame": {k: round(v, 2) for k, v in s.get("frame_stats", {}).items() if k in ("avg_fps", "frame_ms_p50", "frame_ms_p95", "frame_ms_p99", "gpu_ms_avg", "gpu_ms_p95", "game_ms_avg", "render_ms_avg")}})
    (d / "drive_summary.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    for sc in out["scenarios"]:
        print(sc["name"], "done", sc["path_completed"], "kph max/cruise", sc["kph_max"], sc["kph_cruise_mean"], "hits", sc["chassis_hits"],
              "vz max", sc["max_abs_vz_mps_whole_run"], sc["max_vz_where"], "wheels min", sc["min_wheels_in_contact_run"], "seams", {k[-8:]: (v["max_abs_vz_mps"], v["min_wheels_in_contact"]) for k, v in sc["seams"].items()},
              "hitches", sc["hitches_total"], "non-shot", sc["hitches_not_screenshot"], "fps", sc["frame"].get("avg_fps"))


if __name__ == "__main__":
    main()

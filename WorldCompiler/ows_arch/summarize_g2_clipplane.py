"""Summarise a run_g2_clipplane.ps1 run: per config (A = global clip plane on, B = per-process off) the RoadLab view timings
and the G1 6-stage benchmark scenario timings, deltas B-A, and hitch classification.
    python summarize_g2_clipplane.py <run_dir>   -> <run_dir>/G2_CLIPPLANE_SUMMARY.json + .md
"""
import json
import os
import sys

KEYS = ["avg_fps", "frame_ms_avg", "frame_ms_p95", "frame_ms_p99", "game_ms_avg", "render_ms_avg", "gpu_ms_avg", "gpu_ms_p95",
        "draw_calls_avg", "triangles_avg", "process_ram_mb", "dxgi_vram_used_mb"]


def load(path):
    p = os.path.join(path, "raw_results.json")
    return json.load(open(p, encoding="utf-8-sig")) if os.path.exists(p) else None


def classify(h):
    if h.get("during_screenshot"):
        return "screenshot"
    if h.get("shader_jobs", 0) > 0 or h.get("pso_remaining", 0) > 0:
        return "shader_or_pso"
    if h.get("wp_complete") is False:
        return "world_partition_streaming"
    return "other"


def main(run):
    out = {"run": run, "configs": {}}
    for cfg in ("A", "B"):
        d = os.path.join(run, cfg)
        if not os.path.isdir(d):
            continue
        c = {"road_views": {}, "g1_scenarios": {}}
        road = load(os.path.join(d, "road"))
        for v in (road or {}).get("views", []):
            c["road_views"][v["name"]] = {k: v["stats"].get(k) for k in KEYS}
        g1 = load(os.path.join(d, "g1", "benchmark_6stage"))
        for s in (g1 or {}).get("scenarios", []):
            fs = s.get("frame_stats", {})
            hitches = s.get("hitch_events", [])
            kinds = {}
            for h in hitches:
                kinds[classify(h)] = kinds.get(classify(h), 0) + 1
            ps = s.get("portal_summary") or {}
            wins = ps.get("windows", [])
            c["g1_scenarios"][s["name"]] = dict({k: fs.get(k) for k in KEYS if k in fs}, hitches=len(hitches), hitch_kinds=kinds,
                                                active_windows=sum(1 for w in wins if w.get("captures", w.get("capture_count", 0)) > 0))
        out["configs"][cfg] = c
    if "A" in out["configs"] and "B" in out["configs"]:
        delta = {}
        for section in ("road_views", "g1_scenarios"):
            for name, a in out["configs"]["A"][section].items():
                b = out["configs"]["B"][section].get(name)
                if b:
                    delta["%s/%s" % (section, name)] = {k: round(b[k] - a[k], 3) for k in ("gpu_ms_avg", "frame_ms_avg", "render_ms_avg", "game_ms_avg")
                                                        if isinstance(a.get(k), (int, float)) and isinstance(b.get(k), (int, float))}
        out["delta_B_minus_A"] = delta
    json.dump(out, open(os.path.join(run, "G2_CLIPPLANE_SUMMARY.json"), "w"), indent=1)
    lines = ["# G2 clip-plane A/B summary", "", "A = r.AllowGlobalClipPlane=1 (project), B = 0 (per-process override). Deltas are B - A (negative = B faster).", ""]
    for k, v in out.get("delta_B_minus_A", {}).items():
        lines.append("- `%s`: %s" % (k, ", ".join("%s %+.3f ms" % (m, x) for m, x in v.items())))
    open(os.path.join(run, "G2_CLIPPLANE_SUMMARY.md"), "w").write("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main(sys.argv[1])

"""EXP-01 results report: baseline (Phase 1, 6d2fe69 map) vs final (Phase 2/3) from harness raw results + streaming logs.
    python -I exp01_final_report.py <baseline_run_dir> <final_run_dir>
-> WorldCompiler/design/EXP01/EXP01_RESULTS.md + evidence/ (copied screenshots) + EXP01_RESULTS.json
"""
import glob
import json
import os
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from exp01_harness_report import scen_summary, view_summary  # noqa: E402

DES = Path(__file__).resolve().parents[1] / "design/EXP01"
EVD = DES / "evidence"


def raw(d):
    r = sorted(glob.glob(os.path.join(d, "**", "raw_results.json"), recursive=True), key=os.path.getmtime)
    return json.load(open(r[-1], encoding="utf-8-sig")) if r else None


def sector_log(d):
    logs = glob.glob(os.path.join(d, "game_*.log"))
    out = {"requests": [], "ready": [], "stages": [], "summary": []}
    if not logs:
        return out
    for line in open(logs[0], encoding="utf-8", errors="ignore"):
        m = re.search(r"\[TricitySector\] (\S+) request (\w+) -> (\w+) t=([\d.]+) dist=([\d.]+) speed=([\d.]+) closing=(-?[\d.]+) ttr=(-?[\d.]+)", line)
        if m:
            out["requests"].append({"sector": m.group(1), "from": m.group(2), "to": m.group(3), "t": float(m.group(4)), "dist": float(m.group(5)),
                                    "speed": float(m.group(6)), "ttr": float(m.group(8))})
        m = re.search(r"\[TricitySector\] (\S+) ready (\w+) latency=([\d.]+) t=([\d.]+) dist=([\d.]+) speed=([\d.]+)", line)
        if m:
            out["ready"].append({"sector": m.group(1), "state": m.group(2), "latency": float(m.group(3)), "t": float(m.group(4)), "dist": float(m.group(5)), "speed": float(m.group(6))})
        m = re.search(r"\[TricitySector\] summary (\S+) transitions=(\d+) latency_avg=([\d.]+) latency_max=([\d.]+) samples=(\d+) inside_frames=(\d+) inside_not_ready_frames=(\d+)", line)
        if m:
            out["summary"].append({"sector": m.group(1), "transitions": int(m.group(2)), "latency_avg": float(m.group(3)), "latency_max": float(m.group(4)),
                                   "samples": int(m.group(5)), "inside_frames": int(m.group(6)), "inside_not_ready_frames": int(m.group(7))})
    return out


def scen_table(rows):
    h = "| scenario | completed | avg/max km/h | avg FPS | 1% low | p99 ms | max ms | hitches >50 ms | draw calls | VRAM MB | RAM peak MB | wall hits | tilt >45° |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|\n"
    for s in rows:
        h += "| %s | %s | %s/%s | %s | %s | %s | %s | %s | %s | %.0f | %s | %s | %s |\n" % (
            s["name"], "yes" if s["path_completed"] else "**no**", s["avg_kph"], s["max_kph"], s["avg_fps"], s["low_1pct_fps"], s["frame_ms_p99"],
            s["frame_ms_max"], s["hitches_50ms"], s["draw_calls_avg"], s["vram_used_mb"] or 0, s["ram_peak_mb"], s["wall_hits"], "yes" if s["rollover_s"] else "no")
    return h


def view_table(base, fin):
    b = {v["name"]: v for v in base}
    h = "| view | FPS before | FPS after | draw calls before | after | triangles before | after | VRAM before | after |\n|---|---|---|---|---|---|---|---|---|\n"
    for v in fin:
        o = b.get(v["name"], {})
        h += "| %s | %s | %s | %s | %s | %s | %s | %.0f | %.0f |\n" % (v["name"], o.get("fps", "-"), v["fps"], o.get("draw_calls", "-"), v["draw_calls"],
                                                                o.get("triangles", "-"), v["triangles"], o.get("vram_used_mb") or 0, v["vram_used_mb"] or 0)
    return h


def main(base_run, fin_run):
    EVD.mkdir(parents=True, exist_ok=True)
    res = {"baseline_run": base_run, "final_run": fin_run, "runs": {}}
    md = ["# EXP-01 results (Phase 1 baseline vs Phase 2/3)\n",
          "All numbers are from real `-game` sessions on this PC (RTX 4060, 1920x1080, VSync off, no frame cap) driven by the "
          "TricityDriveTest harness with physical input blocked. Nothing here is estimated.\n"]
    for label, d in (("baseline_drive", os.path.join(base_run, "baseline_drive")), ("baseline_views", os.path.join(base_run, "baseline_views")),
                     ("final_drive", os.path.join(fin_run, "final_drive")), ("final_views", os.path.join(fin_run, "final_views")),
                     ("mode1_views", os.path.join(fin_run, "mode1_views")), ("mode1_pass", os.path.join(fin_run, "mode1_pass")),
                     ("mode2_views", os.path.join(fin_run, "mode2_views")), ("mode2_pass", os.path.join(fin_run, "mode2_pass")),
                     ("mode3_views", os.path.join(fin_run, "mode3_views")), ("mode3_pass", os.path.join(fin_run, "mode3_pass"))):
        r = raw(d) if os.path.isdir(d) else None
        if not r:
            continue
        res["runs"][label] = {"scenarios": [scen_summary(s) for s in r.get("scenarios") or []], "views": [view_summary(v) for v in r.get("views") or []],
                              "sector_log": sector_log(d), "complete": r.get("complete")}
    R = res["runs"]
    if "baseline_drive" in R and "final_drive" in R:
        md += ["\n## Driving (same paths before and after)\n", "**Baseline (Phase 1 map)**\n\n", scen_table(R["baseline_drive"]["scenarios"]),
               "\n**Final (Phase 2/3, hybrid predictive streaming)**\n\n", scen_table(R["final_drive"]["scenarios"])]
    if "baseline_views" in R and "final_views" in R:
        md += ["\n## Fixed camera views (2 km -> 10 m and market pilot)\n\n", view_table(R["baseline_views"]["views"], R["final_views"]["views"])]
    md.append("\n## Representation comparison (TricitySector.Mode)\n\n| config | view | FPS | draw calls | triangles | VRAM MB |\n|---|---|---|---|---|---|\n")
    for lab, name in (("final_views", "hybrid (0)"), ("mode1_views", "full detail (1)"), ("mode2_views", "simplified/mid (2)"), ("mode3_views", "far image shells (3)")):
        for v in (R.get(lab, {}).get("views") or []):
            if v["name"] in ("dist_2000m", "dist_1000m", "dist_0600m", "dist_0400m", "dist_0250m", "dist_0100m", "pilot_aerial"):
                md.append("| %s | %s | %s | %s | %s | %.0f |\n" % (name, v["name"], v["fps"], v["draw_calls"], v["triangles"], v["vram_used_mb"] or 0))
    md.append("\n| config | 100 km/h pass: avg FPS | 1% low | max frame ms | hitches >50 ms | draw calls | VRAM MB |\n|---|---|---|---|---|---|---|\n")
    for lab, name in (("final_drive", "hybrid (0)"), ("mode1_pass", "full detail (1)"), ("mode2_pass", "simplified/mid (2)"), ("mode3_pass", "far image shells (3)")):
        for s in (R.get(lab, {}).get("scenarios") or []):
            if s["name"] == "pass_100":
                md.append("| %s | %s | %s | %s | %s | %s | %.0f |\n" % (name, s["avg_fps"], s["low_1pct_fps"], s["frame_ms_max"], s["hitches_50ms"], s["draw_calls_avg"], s["vram_used_mb"] or 0))
    if "final_drive" in R:
        sl = R["final_drive"]["sector_log"]
        md += ["\n## Streaming behaviour during the drives (from `[TricitySector]` log lines)\n\n",
               "| sector | transitions | latency avg s | latency max s | measured loads | frames inside footprint | inside without detail |\n|---|---|---|---|---|---|---|\n"]
        for s in sl["summary"]:
            md.append("| %s | %d | %.3f | %.3f | %d | %d | %d |\n" % (s["sector"], s["transitions"], s["latency_avg"], s["latency_max"], s["samples"], s["inside_frames"], s["inside_not_ready_frames"]))
        md.append("\nPreload requests (state raised before arrival):\n\n| sector | from -> to | dist to footprint m | speed m/s | predicted time-to-reach s |\n|---|---|---|---|---|\n")
        for q in sl["requests"]:
            if q["to"] != "Unloaded" and q["from"] != "Activated":
                md.append("| %s | %s -> %s | %.0f | %.1f | %s |\n" % (q["sector"], q["from"], q["to"], q["dist"], q["speed"], "%.1f" % q["ttr"] if q["ttr"] >= 0 else "-"))
    # evidence screenshots
    pairs = []
    for name in ("dist_2000m", "dist_1000m", "dist_0800m", "dist_0600m", "dist_0400m", "dist_0250m", "dist_0100m", "pilot_coaching_frontage",
                 "pilot_coaching_verandah", "pilot_electronics_row", "pilot_houses_front", "pilot_aerial"):
        got = {}
        for lab, d in (("before", os.path.join(base_run, "baseline_views")), ("after", os.path.join(fin_run, "final_views"))):
            c = glob.glob(os.path.join(d, "out", "shots", "view_*_%s.png" % name))
            if c:
                dst = EVD / ("%s_%s.png" % (name, lab)); shutil.copyfile(c[0], dst); got[lab] = dst.name
        pairs.append((name, got))
    md.append("\n## Screenshots (evidence/)\n\n| view | before | after |\n|---|---|---|\n")
    for name, got in pairs:
        md.append("| %s | %s | %s |\n" % (name, got.get("before", "-"), got.get("after", "-")))
    (DES / "EXP01_RESULTS.md").write_text("".join(md), encoding="utf-8")
    (DES / "EXP01_RESULTS.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    print("wrote", DES / "EXP01_RESULTS.md")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

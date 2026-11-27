"""Summarise one EXP-01 harness run (drives and/or views) from raw_results.json.
    python -I exp01_harness_report.py <harness_dir>   -> <harness_dir>/EXP01_HARNESS_REPORT.json (+ printed table)
Wall hits = chassis collision events whose impact normal is mostly horizontal and whose other actor is not road/ground
(ground contact is reported by the harness too and is not a collision defect).
"""
import glob
import json
import math
import os
import sys

GROUND = ("RoadCol", "SectorGround", "Landscape", "Corr_Col", "EXP01_Landscape")


def scen_summary(sc):
    fs = sc.get("frame_stats") or {}
    ev = sc.get("collision_events") or []
    walls = [e for e in ev if abs((e.get("impact_normal") or [0, 0, 1])[2]) < 0.5 and not any(g in str(e.get("other_actor")) for g in GROUND)]
    samples = [s for s in (sc.get("samples") or []) if s.get("phase") != "settle"]
    kph = [s.get("kph", 0) for s in samples]
    rolled = [s["t"] for s in samples if s.get("rot") and (abs(s["rot"][1]) > 45 or abs(s["rot"][2]) > 45)]
    zs = [s["loc"][2] / 100.0 for s in samples if s.get("loc")]
    stuck = 0.0
    for a, b in zip(samples, samples[1:]):
        if a.get("kph", 0) < 2 and b.get("kph", 0) < 2:
            stuck += b["t"] - a["t"]
    return {
        "name": sc.get("name"), "path_completed": sc.get("path_completed"), "path_idx_reached": sc.get("path_idx_reached"),
        "path_points": sc.get("path_points"), "avg_kph": round(sum(kph) / len(kph), 1) if kph else None, "max_kph": round(max(kph), 1) if kph else None,
        "avg_fps": round(fs.get("gameplay_avg_fps") or fs.get("avg_fps") or 0, 1), "low_1pct_fps": round(fs.get("gameplay_1pct_low_fps") or 0, 1),
        "frame_ms_p99": round(fs.get("gameplay_wall_ms_p99") or fs.get("wall_frame_ms_p99") or 0, 2), "frame_ms_max": round(fs.get("gameplay_wall_ms_max") or 0, 1),
        "hitches_33ms": fs.get("gameplay_hitches_over_33ms"), "hitches_50ms": fs.get("gameplay_hitches_over_50ms"), "hitches_100ms": fs.get("gameplay_hitches_over_100ms"),
        "gpu_ms_p50": round(fs.get("gpu_ms_p50") or 0, 2), "draw_calls_avg": round(fs.get("draw_calls_avg") or 0), "draw_calls_max": fs.get("draw_calls_max"),
        "triangles_avg": round(fs.get("triangles_avg") or 0), "ram_peak_mb": fs.get("peak_process_ram_mb"), "vram_used_mb": fs.get("dxgi_vram_used_mb"),
        "tex_pool_mb": fs.get("tex_pool_used_mb"), "wp_incomplete_frames": fs.get("wp_incomplete_frames"), "shader_compile_frames": fs.get("shader_compile_frames"),
        "wall_hits": len(walls), "wall_hit_actors": sorted({str(e.get("other_actor")) for e in walls})[:12],
        "rollover_s": rolled[:5], "z_min_m": round(min(zs), 2) if zs else None, "stopped_s": round(stuck, 1),
        "physical_input_blocked": sc.get("physical_input_blocked"), "external_input_events": sc.get("external_input_events"),
    }


def view_summary(v):
    st = v.get("stats") or {}
    return {"name": v.get("name"), "fps": round(st.get("avg_fps") or 0, 1), "gpu_ms_p50": round(st.get("gpu_ms_p50") or 0, 2),
            "draw_calls": round(st.get("draw_calls_avg") or 0), "triangles": round(st.get("triangles_avg") or 0),
            "vram_used_mb": st.get("dxgi_vram_used_mb"), "ram_mb": st.get("process_ram_mb"), "instances": v.get("instance_count"),
            "visible_prims": v.get("visible_primitive_components")}


def main(d):
    raws = sorted(glob.glob(os.path.join(d, "**", "raw_results.json"), recursive=True), key=os.path.getmtime)
    if not raws:
        print("no raw_results.json in", d); sys.exit(2)
    raw = json.load(open(raws[-1], encoding="utf-8-sig"))
    out = {"schema": "exp01-harness-report-v1", "dir": d, "complete": raw.get("complete"), "map": (raw.get("environment") or {}).get("map"),
           "gpu": (raw.get("environment") or {}).get("gpu_adapter"),
           "scenarios": [scen_summary(s) for s in raw.get("scenarios") or []], "views": [view_summary(v) for v in raw.get("views") or []],
           "notes": raw.get("notes")}
    json.dump(out, open(os.path.join(d, "EXP01_HARNESS_REPORT.json"), "w"), indent=1)
    for s in out["scenarios"]:
        print("%-15s done=%s kph avg/max=%s/%s fps=%s 1%%low=%s p99=%sms max=%sms hitch>50=%s dc=%s vram=%s wall_hits=%s %s roll=%s stop=%ss" % (
            s["name"], s["path_completed"], s["avg_kph"], s["max_kph"], s["avg_fps"], s["low_1pct_fps"], s["frame_ms_p99"], s["frame_ms_max"],
            s["hitches_50ms"], s["draw_calls_avg"], s["vram_used_mb"], s["wall_hits"], s["wall_hit_actors"][:3], s["rollover_s"], s["stopped_s"]))
    for v in out["views"]:
        print("%-28s fps=%s gpu=%sms dc=%s tris=%s vram=%s" % (v["name"], v["fps"], v["gpu_ms_p50"], v["draw_calls"], v["triangles"], v["vram_used_mb"]))


if __name__ == "__main__":
    main(sys.argv[1])

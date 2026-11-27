"""M35 route validation + performance report from one drive (editor game or packaged game).
    python m35_drive_report.py <game_log> <dir> <stage>
  -> <dir>/M35_ROUTE_VALIDATION_<stage>.json, <dir>/M35_PERFORMANCE_REPORT_<stage>.json
PASSED only if: harness results complete, path completed, ARRIVED logged by ATricityArrivalZone, final position within 60 m of the
goal, no fall-through (z never > 5 m below the lowest route road Z) and no rollover (|roll| or |pitch| > 60 deg).
"""
import glob
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def main(log, d, stage, direction="forward"):
    sel = json.load(open(os.path.join(HERE, "m35_selection.json"), encoding="utf-8"))
    rev = direction == "reverse"
    raws = glob.glob(os.path.join(d, "**", "raw_results.json"), recursive=True)
    raw = json.load(open(raws[0], encoding="utf-8-sig")) if raws else {}
    sc = (raw.get("scenarios") or [{}])[0]
    txt = open(log, encoding="utf-8", errors="ignore").read() if os.path.exists(log) else ""
    arrived = re.search(r"\[TricityArrival\] ARRIVED dest=(\S+) name=\"([^\"]*)\" trip_s=([\d.]+) travelled_m=([\d.]+)", txt)
    gps = re.search(r"\[TricityArrival\] GPS destination (\S+) (SELECTED|FAILED) \(route (\d+) m, remaining (\d+) m, corridor graph loaded=(\d)", txt)
    missing = sorted(set(re.findall(r"(?:Failed to load|Couldn't find file for package|Can't find file for asset)[^\r\n]{0,160}", txt)))[:20]
    samples = sc.get("samples") or []
    locs = [s["loc"] for s in samples if s.get("loc") and s.get("phase") != "settle"]
    dist = sum(math.dist(a[:2], b[:2]) for a, b in zip(locs, locs[1:]) if math.dist(a[:2], b[:2]) < 5000) / 100.0
    zmin_road = sel["coverage"]["z_min_m"] * 100.0
    fell = [s["t"] for s in samples if s.get("loc") and s["loc"][2] < zmin_road - 500.0]
    rolled = [s["t"] for s in samples if s.get("rot") and (abs(s["rot"][1]) > 60 or abs(s["rot"][2]) > 60)]
    gx, gy = sel["reverse_arrival_pad"]["center_enu_m"] if rev else sel["goal"]["enu_m"]
    end = locs[-1] if locs else None
    end_dist = math.hypot(end[0] / 100.0 - gx, -end[1] / 100.0 - gy) if end else None
    kph = [s.get("kph", 0) for s in samples if s.get("phase") != "settle"]
    fs = sc.get("frame_stats") or {}
    checks = {
        "results_complete": bool(raw.get("complete")),
        "path_completed": bool(sc.get("path_completed")),
        "arrival_logged": bool(arrived),
        "arrival_at_expected_destination": bool(arrived) and arrived.group(1) == ("DEST_AMITY_82A" if rev else "DEST_SUKHNA_PARKING"),
        "ended_within_60m_of_goal": end_dist is not None and end_dist <= 60.0,
        "no_fall_through": not fell,
        "no_rollover": not rolled,
        "gps_destination_selected": bool(gps and gps.group(2) == "SELECTED"),
    }
    required = ["results_complete", "path_completed", "arrival_logged", "arrival_at_expected_destination", "ended_within_60m_of_goal", "no_fall_through", "no_rollover"]
    verdict = "PASSED" if all(checks[k] for k in required) else "FAILED"
    route = {"schema": "m35-route-validation-v1", "stage": stage, "verdict": verdict, "checks": checks,
             "summary": {"distance_travelled_m": round(dist, 1), "route_length_m": sel["reverse_route"]["length_m"] if rev else sel["route_length_m"], "direction": direction,
                         "journey_s": float(arrived.group(3)) if arrived else (samples[-1]["t"] if samples else None),
                         "arrival": {"dest": arrived.group(1), "name": arrived.group(2), "trip_s": float(arrived.group(3)),
                                     "travelled_m": float(arrived.group(4))} if arrived else None,
                         "gps": {"status": gps.group(2), "route_m": int(gps.group(3)), "remaining_m": int(gps.group(4)),
                                 "corridor_graph_loaded": gps.group(5) == "1"} if gps else None,
                         "end_distance_to_goal_m": round(end_dist, 1) if end_dist is not None else None,
                         "avg_kph": round(sum(kph) / len(kph), 1) if kph else None, "max_kph": round(max(kph), 1) if kph else None,
                         "path_idx_reached": sc.get("path_idx_reached"), "path_points": sc.get("path_points"),
                         "fall_through_times_s": fell[:10], "rollover_times_s": rolled[:10],
                         "vehicle_resets_or_stream_teleports": sc.get("stream_teleports"), "stuck_on": (sc.get("collision_events") or [{}])[-1].get("other_actor") if not sc.get("path_completed") else None, "missing_assets_in_log": missing}}
    perf = {"schema": "m35-performance-v1", "stage": stage,
            "avg_fps": fs.get("gameplay_avg_fps", fs.get("avg_fps")), "one_pct_low_fps": fs.get("gameplay_1pct_low_fps", fs.get("true_1pct_low_fps")),
            "min_fps": round(1000.0 / fs["gameplay_wall_ms_max"], 1) if fs.get("gameplay_wall_ms_max") else None,
            "frame_ms": {k: fs.get(k) for k in ("frame_ms_avg", "frame_ms_p95", "frame_ms_p99")},
            "game_ms_avg": fs.get("game_ms_avg"), "render_ms_avg": fs.get("render_ms_avg"), "gpu_ms_avg": fs.get("gpu_ms_avg"), "gpu_ms_p99": fs.get("gpu_ms_p99"),
            "peak_ram_mb": fs.get("peak_process_ram_mb"), "vram_mb": fs.get("dxgi_vram_used_mb"),
            "hitches_over_33ms": fs.get("gameplay_hitches_over_33ms"), "hitches_over_100ms": fs.get("gameplay_hitches_over_100ms"),
            "wp_incomplete_frames": fs.get("wp_incomplete_frames"), "shader_compile_frames": fs.get("shader_compile_frames"),
            "draw_calls_avg": fs.get("draw_calls_avg"), "triangles_avg": fs.get("triangles_avg")}
    json.dump(route, open(os.path.join(d, "M35_ROUTE_VALIDATION_%s.json" % stage), "w"), indent=1)
    json.dump(perf, open(os.path.join(d, "M35_PERFORMANCE_REPORT_%s.json" % stage), "w"), indent=1)
    print(json.dumps({"verdict": verdict, "checks": checks, "distance_m": route["summary"]["distance_travelled_m"],
                      "avg_fps": perf["avg_fps"], "one_pct_low": perf["one_pct_low_fps"]}, indent=1))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else "forward")

r"""G1 Hardened Runtime Validation Analyzer & Quantitative Report Generator.

Reads raw_results.json and game logs across all suites (views, visual_parallax, edge_cases, benchmark_6stage, continuous_demo),
extracts profilegpu SceneCapture pass costs, computes HDR luminance stats, parallax deltas, 10-cycle verification,
6-stage benchmark table (Exterior Only, 0, 1, 2, 4 windows, Post-Unload), and creates visual contact sheets.

Usage:
  C:\Python313\python.exe g1_analyze_results.py <run_dir>
"""
import glob
import json
import math
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw


def load_json(path):
    if not os.path.exists(path):
        return None
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def img_center_stats(png_path):
    """Mean luminance and RGB of center crop (window region) for HDR / exposure comparison."""
    if not png_path or not os.path.exists(png_path):
        return None
    im = np.asarray(Image.open(png_path).convert("RGB"), dtype=np.float32) / 255.0
    h, w, _ = im.shape
    crop = im[int(h * 0.25):int(h * 0.75), int(w * 0.25):int(w * 0.75)]
    lum = 0.2126 * crop[:, :, 0] + 0.7152 * crop[:, :, 1] + 0.0722 * crop[:, :, 2]
    return {
        "mean_lum": round(float(lum.mean()), 4),
        "std_lum": round(float(lum.std()), 4),
        "p95_lum": round(float(np.percentile(lum, 95)), 4),
        "clipped_white_pct": round(float((lum > 0.98).mean() * 100.0), 3),
        "mean_rgb": [round(float(crop[:, :, c].mean()), 4) for c in range(3)],
    }


def parse_profilegpu_scenecapture(log_path):
    if not log_path or not os.path.exists(log_path):
        return []
    text = open(log_path, encoding="utf-8", errors="replace").read()
    dumps = []
    cur = None
    for line in text.splitlines():
        m_frame = re.search(r"100\.0%\s*([\d.]+)ms\s+(?:FRAME|Frame|Scene|RenderGraph)", line)
        if m_frame and "SceneCapture" not in line:
            if cur is not None:
                dumps.append(cur)
            cur = {"total_ms": float(m_frame.group(1)), "scene_captures": []}
        if cur is not None and ("SceneCapture" in line or "CaptureScene" in line or "TricityPortalWindow" in line):
            m_sc = re.search(r"([\d.]+)%\s*([\d.]+)ms\s+(.+)$", line)
            if m_sc:
                cur["scene_captures"].append({
                    "pct": float(m_sc.group(1)),
                    "ms": float(m_sc.group(2)),
                    "label": m_sc.group(3).strip()[:120],
                })
    if cur is not None:
        dumps.append(cur)
    return dumps


def make_contact_sheet(image_paths, out_path, cols=3, cell_w=640, cell_h=360):
    imgs = [(os.path.basename(p), p) for p in image_paths if os.path.exists(p)]
    if not imgs:
        return None
    rows = math.ceil(len(imgs) / cols)
    bar_h = 26
    canvas = Image.new("RGB", (cols * cell_w, rows * (cell_h + bar_h)), (18, 20, 24))
    draw = ImageDraw.Draw(canvas)
    for idx, (name, p) in enumerate(imgs):
        r, c = divmod(idx, cols)
        x0, y0 = c * cell_w, r * (cell_h + bar_h)
        im = Image.open(p).convert("RGB").resize((cell_w, cell_h), Image.Resampling.LANCZOS)
        canvas.paste(im, (x0, y0 + bar_h))
        draw.rectangle([x0, y0, x0 + cell_w, y0 + bar_h], fill=(28, 32, 40))
        draw.text((x0 + 8, y0 + 6), name, fill=(235, 240, 248))
    canvas.save(out_path, quality=92)
    return out_path


def analyze(run_dir):
    report = {"run_dir": run_dir, "suites": {}}

    # ---- 1. Visual, All-4-Windows, Parallax & HDR
    vp = load_json(os.path.join(run_dir, "visual_parallax", "raw_results.json"))
    if vp and vp.get("scenarios"):
        sc = vp["scenarios"][0]
        samples = sc.get("samples", [])
        crouched_zs = [s["cam_loc"][2] for s in samples if s.get("crouched") and "cam_loc" in s]
        standing_zs = [
            s["cam_loc"][2]
            for s in samples
            if (not s.get("crouched")) and 18.6 <= s.get("t", 0) <= 19.5 and "cam_loc" in s
        ]
        win_local = [s["portal_win_cam_local"] for s in samples if "portal_win_cam_local" in s]
        traffic_locs = [s["portal_traffic_loc"] for s in samples if "portal_traffic_loc" in s]
        traffic_kphs = [s["portal_traffic_kph"] for s in samples if "portal_traffic_kph" in s]
        traffic_wheels = [s["portal_traffic_wheels"] for s in samples if "portal_traffic_wheels" in s]
        shots_dir = os.path.join(run_dir, "visual_parallax", "shots")
        hdr_cmp = {
            "mode1_raw_scenecolor": img_center_stats(os.path.join(shots_dir, "G1_visual_all4_parallax_hdr_15_hdr_raw_scenecolor_mode1.png")),
            "mode0_finalcolor_single_tonemap": img_center_stats(os.path.join(shots_dir, "G1_visual_all4_parallax_hdr_16_hdr_finalcolor_single_tonemap_mode0.png")),
            "exterior_street_ref": img_center_stats(os.path.join(run_dir, "views", "shots", "view_00_G1_street_exterior_and_traffic.png")),
        }
        report["suites"]["visual_parallax"] = {
            "frames": sc.get("frames"),
            "frame_stats": sc.get("frame_stats"),
            "portal_summary": sc.get("portal_summary"),
            "standing_cam_z_avg": sum(standing_zs) / len(standing_zs) if standing_zs else None,
            "crouched_cam_z_avg": sum(crouched_zs) / len(crouched_zs) if crouched_zs else None,
            "crouch_cam_drop_cm": (
                (sum(standing_zs) / len(standing_zs) - sum(crouched_zs) / len(crouched_zs))
                if (standing_zs and crouched_zs) else None
            ),
            "win_local_x_range_cm": (min(v[0] for v in win_local), max(v[0] for v in win_local)) if win_local else None,
            "win_local_y_range_cm": (min(v[1] for v in win_local), max(v[1] for v in win_local)) if win_local else None,
            "win_local_z_range_cm": (min(v[2] for v in win_local), max(v[2] for v in win_local)) if win_local else None,
            "traffic_max_kph": max(traffic_kphs) if traffic_kphs else 0.0,
            "traffic_min_wheels": min(traffic_wheels) if traffic_wheels else 0,
            "traffic_max_wheels": max(traffic_wheels) if traffic_wheels else 0,
            "traffic_span_m": (
                math.hypot(max(v[0] for v in traffic_locs) - min(v[0] for v in traffic_locs),
                           max(v[1] for v in traffic_locs) - min(v[1] for v in traffic_locs)) / 100.0
                if traffic_locs else 0.0
            ),
            "hdr_comparison": hdr_cmp,
            "start_pawn_loc": samples[0].get("pawn_loc") if samples else None,
            "end_pawn_loc": samples[-1].get("pawn_loc") if samples else None,
        }
        shots = sorted(glob.glob(os.path.join(shots_dir, "*.png")))
        if shots:
            make_contact_sheet(shots, os.path.join(run_dir, "G1_visual_parallax_contact.jpg"), cols=3)

    # ---- 2. Edge Cases & 10-Cycle Stress
    ec = load_json(os.path.join(run_dir, "edge_cases", "raw_results.json"))
    if ec and ec.get("scenarios"):
        ec_out = []
        for sc in ec["scenarios"]:
            samples = sc.get("samples", [])
            states_seen = []
            for s in samples:
                st = s.get("portal_interior_state")
                if st and (not states_seen or states_seen[-1] != st):
                    states_seen.append(st)
            ec_out.append({
                "name": sc["name"],
                "states_sequence": states_seen,
                "portal_summary": sc.get("portal_summary"),
                "max_ext_reqs": max((s.get("portal_ext_req_count", 0) for s in samples), default=0),
                "final_ext_reqs": samples[-1].get("portal_ext_req_count") if samples else None,
                "final_interior_state": samples[-1].get("portal_interior_state") if samples else None,
                "final_auth_occ": samples[-1].get("portal_interior_auth_occ") if samples else None,
                "ram_start_mb": samples[0].get("ram_used_mb") if samples else None,
                "ram_end_mb": samples[-1].get("ram_used_mb") if samples else None,
                "vram_start_mb": samples[0].get("dxgi_vram_used_mb") if samples else None,
                "vram_end_mb": samples[-1].get("dxgi_vram_used_mb") if samples else None,
            })
        report["suites"]["edge_cases"] = ec_out

    # ---- 3. 6-Stage Benchmarks
    bm = load_json(os.path.join(run_dir, "benchmark_6stage", "raw_results.json"))
    if bm and bm.get("scenarios"):
        rows = []
        prev_caps = {}
        for sc in bm["scenarios"]:
            fs = sc.get("frame_stats", {})
            ps = sc.get("portal_summary", {})
            samples = sc.get("samples", [])
            tail = [s for s in samples if s.get("t", 0) >= 3.0]
            act_counts = [s.get("portal_active_windows", 0) for s in tail]
            wins = ps.get("windows", []) if ps else []
            delta_caps = {}
            for w in wins:
                wid = w["id"]
                c = w.get("captures", 0)
                delta_caps[wid] = max(0, c - prev_caps.get(wid, 0))
                prev_caps[wid] = c
            # Mode of active_windows over steady-state tail
            mode_act = max(set(act_counts), key=act_counts.count) if act_counts else 0
            ints = ps.get("interiors", []) if ps else []
            int0 = ints[0] if ints else {}
            srcs = ps.get("exterior_sources", []) if ps else []
            src0 = srcs[0] if srcs else {}
            rows.append({
                "name": sc["name"],
                "interior_state_end": int0.get("state"),
                "interior_loaded_end": int0.get("loaded"),
                "ext_reqs_end": src0.get("request_count"),
                "active_windows_mode": mode_act,
                "active_windows_max": max(act_counts) if act_counts else 0,
                "delta_captures_by_window": delta_caps,
                "delta_captures_total": sum(delta_caps.values()),
                "rt_res": next((f"{w['rt_w']}x{w['rt_h']}" for w in wins if w.get("rt_w", 0) > 0), "0x0"),
                "avg_fps": round(fs.get("gameplay_avg_fps") or fs.get("avg_fps") or 0.0, 2),
                "low_1pct_fps": round(fs.get("gameplay_1pct_low_fps") or fs.get("true_1pct_low_fps") or 0.0, 2),
                "gpu_ms_avg": round(fs.get("gpu_ms_avg") or 0.0, 3),
                "gpu_ms_p95": round(fs.get("gpu_ms_p95") or 0.0, 3),
                "game_ms_avg": round(fs.get("game_ms_avg") or 0.0, 3),
                "render_ms_avg": round(fs.get("render_ms_avg") or 0.0, 3),
                "frame_ms_avg": round(fs.get("gameplay_wall_ms_avg") or fs.get("frame_ms_avg") or 0.0, 3),
                "draw_calls_avg": round(fs.get("draw_calls_avg") or 0.0, 1),
                "triangles_avg": round(fs.get("triangles_avg") or 0.0, 0),
                "process_ram_mb": round(fs.get("process_ram_mb") or 0.0, 1),
                "dxgi_vram_used_mb": round(fs.get("dxgi_vram_used_mb") or 0.0, 1),
                "tex_pool_used_mb": round(fs.get("tex_pool_used_mb") or 0.0, 1),
                "last_ready_ms": round((int0.get("last_ready_s") or -1.0) * 1000.0, 1),
                "last_unload_ms": round((int0.get("last_unload_s") or -1.0) * 1000.0, 1),
            })
        report["suites"]["benchmark_6stage"] = rows
        report["suites"]["profilegpu_benchmark"] = parse_profilegpu_scenecapture(
            os.path.join(run_dir, "game_g1_benchmark_6stage.log")
        )
        bshots = sorted(glob.glob(os.path.join(run_dir, "benchmark_6stage", "shots", "*.png")))
        if bshots:
            make_contact_sheet(bshots, os.path.join(run_dir, "G1_benchmark_6stage_contact.jpg"), cols=3)

    # ---- 4. Continuous Demo
    cd = load_json(os.path.join(run_dir, "continuous_demo", "raw_results.json"))
    if cd and cd.get("scenarios"):
        sc = cd["scenarios"][0]
        samples = sc.get("samples", [])
        states_seen = []
        for s in samples:
            st = s.get("portal_interior_state")
            if st and (not states_seen or states_seen[-1] != st):
                states_seen.append(st)
        report["suites"]["continuous_demo"] = {
            "frame_stats": sc.get("frame_stats"),
            "portal_summary": sc.get("portal_summary"),
            "states_sequence": states_seen,
            "final_interior_state": samples[-1].get("portal_interior_state") if samples else None,
            "final_ext_reqs": samples[-1].get("portal_ext_req_count") if samples else None,
        }
        dshots = sorted(glob.glob(os.path.join(run_dir, "continuous_demo", "shots", "*.png")))
        if dshots:
            make_contact_sheet(dshots, os.path.join(run_dir, "G1_continuous_demo_contact.jpg"), cols=3)

    out_json = os.path.join(run_dir, "g1_analysis_report.json")
    json.dump(report, open(out_json, "w"), indent=2)
    print("Wrote analysis report:", out_json)


if __name__ == "__main__":
    analyze(sys.argv[1])

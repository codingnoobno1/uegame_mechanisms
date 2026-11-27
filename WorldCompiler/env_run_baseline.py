"""Phase 1 Baseline Profiling Runner (Tricity_VehicleLab & Tricity_Master).

Runs controlled, reproducible capped (60 FPS) and uncapped benchmarks on the
UNMODIFIED baseline maps using UTricityDriveTestSubsystem + Unreal Insights (.utrace)
+ profilegpu + stat streaming + nvidia-smi cross-verification, with intrusive
debug logging and on-screen messages disabled.
"""
import csv
import json
import math
import re
import subprocess
import sys
import time
from pathlib import Path

PROJECT = r"D:\uegame\amityhorror\amityhorror.uproject"
EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
HERE = Path(__file__).resolve().parent
COMPILED = HERE / "WorldData" / "Compiled" / "mohali_82a_amity"
OUT_ROOT = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\EnvironmentLab\Baseline")

sys.path.insert(0, str(HERE))
import vehicle_scenarios as vs


def build_straight_route(lanes, nxt, roads, win, length_m=240.0):
    in_win = [l for l in lanes.values() if all(vs.inside(p, win) for p in l["points"])]
    hw = lambda l: roads.get(l["road"], {}).get("highway")
    rb = lambda l: roads.get(l["road"], {}).get("roundabout") in (True, "True")
    best = None
    for l in in_win:
        if hw(l) != "tertiary" or rb(l):
            continue
        ids, pts, vmax, _ = vs.chain(lanes, nxt, l["id"], length_m, prefer=("straight",), win=win)
        L = vs.length(pts)
        if L < 150:
            continue
        dev = vs.max_deviation_from_chord(pts)
        score = L - 20 * dev
        if dev < 6 and (best is None or score > best[0]):
            best = (score, ids, pts, vmax)
    _, ids, pts, vmax = best
    return ids, pts, vs.profile(pts, vmax)


def build_wp_route(lanes, nxt, roads):
    hw = lambda l: roads.get(l["road"], {}).get("highway")
    rb = lambda l: roads.get(l["road"], {}).get("roundabout") in (True, "True")
    region = (-1000.0, 1000.0, -1000.0, 1000.0)
    best = None
    for l in lanes.values():
        if rb(l) or hw(l) not in ("tertiary", "primary", "secondary") or not all(vs.inside(p, region, 40) for p in l["points"]):
            continue
        ids, pts, vmax, _ = vs.chain(lanes, nxt, l["id"], 650, win=region)
        key = (len(vs.tiles_crossed(pts)), vs.length(pts))
        if best is None or key > best[0]:
            best = (key, ids, pts, vmax)
    _, ids, pts, vmax = best
    return ids, pts, vs.profile(pts, vmax)


def make_scenario(name, pts, v, cap_kph, fps_cap, env_profile="", profile_gpu_at_t=8.0, shots=()):
    sc = vs.scenario(name, pts, v, cap=cap_kph, shots=shots, stop_s=2.0, timeout_pad=12.0)
    sc["settle_s"] = 3.0
    sc["fps_cap"] = fps_cap
    if env_profile:
        sc["env_profile"] = env_profile
    sc["profile_gpu_at_t"] = profile_gpu_at_t
    sc["disable_screen_messages"] = True
    sc["hide_hud"] = False
    return sc


def parse_profilegpu(log_path: Path):
    """Extract GPU pass summary lines from Unreal log after `profilegpu`."""
    if not log_path.exists():
        return []
    lines = log_path.read_text(encoding="utf-8", errors="ignore").splitlines()
    blocks = []
    cur = None
    for ln in lines:
        if "LogRHI: Display: Perf marker" in ln or "Total Time" in ln and "LogRHI" in ln:
            pass
        if "DrawEvents" in ln or "LogRHI:" in ln and ("ms " in ln or "Total " in ln):
            if "100.0%" in ln and "Scene" in ln:
                if cur:
                    blocks.append(cur)
                cur = [ln]
            elif cur is not None and len(cur) < 65:
                cur.append(ln)
    if cur:
        blocks.append(cur)
    return blocks


def parse_nvidia_smi(csv_path: Path):
    if not csv_path.exists():
        return {}
    gpu_util, mem_used, power = [], [], []
    with csv_path.open("r", encoding="utf-8", errors="ignore") as f:
        rdr = csv.reader(f)
        header = next(rdr, None)
        for row in rdr:
            if len(row) < 4:
                continue
            try:
                gpu_util.append(float(row[1].replace("%", "").strip()))
            except ValueError:
                pass
            try:
                mem_used.append(float(row[2].replace("MiB", "").strip()))
            except ValueError:
                pass
            if len(row) >= 5:
                try:
                    power.append(float(row[4].replace("W", "").strip()))
                except ValueError:
                    pass
    if not mem_used:
        return {}
    return {
        "smi_samples": len(mem_used),
        "smi_gpu_util_avg_pct": round(sum(gpu_util) / len(gpu_util), 1) if gpu_util else 0.0,
        "smi_gpu_util_max_pct": round(max(gpu_util), 1) if gpu_util else 0.0,
        "smi_vram_avg_mib": round(sum(mem_used) / len(mem_used), 1),
        "smi_vram_max_mib": round(max(mem_used), 1),
        "smi_power_avg_w": round(sum(power) / len(power), 1) if power else 0.0,
    }


def run_unreal_leg(leg_name, map_url, spec_obj, res="1600x900"):
    leg_dir = OUT_ROOT / leg_name
    leg_dir.mkdir(parents=True, exist_ok=True)
    spec_obj["out_dir"] = str(leg_dir.resolve()).replace("\\", "/")
    spec_path = leg_dir / "spec.json"
    spec_path.write_text(json.dumps(spec_obj, indent=2), encoding="utf-8")

    log_path = leg_dir / "game.log"
    gpu_csv = leg_dir / "nvidia_smi.csv"
    trace_path = leg_dir / f"{leg_name}.utrace"
    rx, ry = res.split("x")

    smi = subprocess.Popen(
        ["nvidia-smi", "--query-gpu=timestamp,utilization.gpu,memory.used,memory.total,power.draw,clocks.gr",
         "--format=csv", "-lms", "500", "-f", str(gpu_csv)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    cmd = [
        EDITOR, PROJECT, map_url,
        "-game", "-windowed", f"-ResX={rx}", f"-ResY={ry}",
        "-NoAmityStartMenu",
        f"-TricityDriveTest={str(spec_path.resolve()).replace(chr(92), '/')}",
        "-unattended", "-nosplash", "-nosound", "-noxgeshadercompile",
        "-LogCmds=LogTemp Warning,LogBlueprintUserMessages Warning",
        f"-trace=cpu,gpu,frame,bookmark,loadtime,rhimemory",
        f"-tracefile={str(trace_path.resolve())}",
        f"-abslog={str(log_path.resolve())}",
    ]
    print(f"[{leg_name}] Launching {map_url} ...")
    t0 = time.time()
    proc = subprocess.Popen(cmd)
    try:
        proc.wait(timeout=360)
    except subprocess.TimeoutExpired:
        print(f"[{leg_name}] Timeout reached, terminating")
        proc.kill()
    finally:
        smi.terminate()
    dt = time.time() - t0
    print(f"[{leg_name}] Finished rc={proc.returncode} in {dt:.1f}s (trace_exists={trace_path.exists()})")
    return leg_dir, log_path, gpu_csv, trace_path


def main():
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    lanes, nxt, roads = vs.load()
    _, lab_pts, lab_v = build_straight_route(lanes, nxt, roads, vs.LAB_WINDOW_M)
    _, wp_pts, wp_v = build_wp_route(lanes, nxt, roads)

    lab_spec = {
        "label": "baseline_vehicle_lab",
        "warmup_s": 10.0,
        "scenarios": [
            make_scenario("Base_VehicleLab_Med_Cap60", lab_pts, lab_v, cap_kph=45, fps_cap=60,
                          profile_gpu_at_t=8.0, shots=[(7.0, "cap60_hud")]),
            make_scenario("Base_VehicleLab_Med_Uncapped", lab_pts, lab_v, cap_kph=45, fps_cap=0,
                          profile_gpu_at_t=8.0, shots=[(7.0, "uncapped_hud")]),
        ]
    }
    wp_spec = {
        "label": "baseline_tricity_master_wp",
        "warmup_s": 10.0,
        "scenarios": [
            make_scenario("Base_MasterWP_Med_Cap60", wp_pts, wp_v, cap_kph=50, fps_cap=60,
                          profile_gpu_at_t=10.0, shots=[(9.0, "wp_cap60")]),
            make_scenario("Base_MasterWP_Med_Uncapped", wp_pts, wp_v, cap_kph=50, fps_cap=0,
                          profile_gpu_at_t=10.0, shots=[(9.0, "wp_uncapped")]),
        ]
    }

    legs = [
        ("vehicle_lab", "/Game/Tricity_UT/Simulation/Tricity_VehicleLab", lab_spec),
        ("master_wp", "/Game/Tricity_UT/MasterWorld/Tricity_Master?game=/Game/Tricity_UT/Simulation/BP_TricityLabGameMode.BP_TricityLabGameMode_C", wp_spec),
    ]

    summary_rows = []
    full_summary = {}
    for leg_name, map_url, spec in legs:
        leg_dir = OUT_ROOT / leg_name
        raw_path = leg_dir / "raw_results.json"
        log_path = leg_dir / "game.log"
        gpu_csv = leg_dir / "nvidia_smi.csv"
        trace_path = leg_dir / f"{leg_name}.utrace"
        if raw_path.exists() and "--force" not in sys.argv:
            print(f"[{leg_name}] Reusing completed baseline telemetry at {raw_path}")
        else:
            leg_dir, log_path, gpu_csv, trace_path = run_unreal_leg(leg_name, map_url, spec)
        if not raw_path.exists():
            print(f"[{leg_name}] ERROR: raw_results.json missing!")
            continue
        raw = json.loads(raw_path.read_text(encoding="utf-8"))
        smi_stats = parse_nvidia_smi(gpu_csv)
        pgpu = parse_profilegpu(log_path)
        full_summary[leg_name] = {
            "env": raw.get("environment", {}),
            "smi": smi_stats,
            "trace_file": str(trace_path) if trace_path.exists() else None,
            "trace_size_mb": round(trace_path.stat().st_size / (1024 * 1024), 2) if trace_path.exists() else 0.0,
            "profilegpu_blocks": pgpu,
            "scenarios": [],
        }
        for sc in raw.get("scenarios", []):
            fs = sc.get("frame_stats", {})
            row = {
                "Leg": leg_name,
                "Scenario": sc.get("name"),
                "FpsCap": sc.get("fps_cap"),
                "Frames": sc.get("frames"),
                "AvgFPS": round(fs.get("avg_fps", 0.0), 2),
                "True1PctLowFPS": round(fs.get("true_1pct_low_fps", 0.0), 2),
                "True01PctLowFPS": round(fs.get("true_01pct_low_fps", 0.0), 2),
                "P99LowFPS": round(fs.get("p99_low_fps", 0.0), 2),
                "AvgFrameMs": round(fs.get("wall_frame_ms_avg", 0.0), 2),
                "P95FrameMs": round(fs.get("wall_frame_ms_p95", 0.0), 2),
                "MaxFrameMs": round(fs.get("wall_frame_ms_max", 0.0), 2),
                "AvgGpuMs": round(fs.get("gpu_ms_avg", 0.0), 2),
                "P95GpuMs": round(fs.get("gpu_ms_p95", 0.0), 2),
                "AvgGameMs": round(fs.get("game_ms_avg", 0.0), 2),
                "AvgRenderMs": round(fs.get("render_ms_avg", 0.0), 2),
                "AvgDrawCalls": round(fs.get("draw_calls_avg", 0.0), 1),
                "AvgTriangles": round(fs.get("triangles_avg", 0.0), 0),
                "Hitches33ms": fs.get("hitches_over_33ms", 0),
                "Hitches50ms": fs.get("hitches_over_50ms", 0),
                "Hitches100ms": fs.get("hitches_over_100ms", 0),
                "WPIncompleteFrames": fs.get("wp_incomplete_frames", 0),
                "ShaderCompileFrames": fs.get("shader_compile_frames", 0),
                "DxgiVramMb": round(fs.get("dxgi_vram_used_mb", 0.0), 1),
                "TexPoolMb": round(fs.get("tex_pool_used_mb", 0.0), 1),
                "ProcessRamMb": round(fs.get("process_ram_mb", 0.0), 1),
                "SmiVramAvgMiB": smi_stats.get("smi_vram_avg_mib", 0.0),
                "SmiGpuUtilAvgPct": smi_stats.get("smi_gpu_util_avg_pct", 0.0),
            }
            summary_rows.append(row)
            full_summary[leg_name]["scenarios"].append({
                "metrics": row,
                "hitch_events": sc.get("hitch_events", []),
            })

    if summary_rows:
        csv_out = OUT_ROOT / "baseline_metrics.csv"
        with csv_out.open("w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=list(summary_rows[0].keys()))
            w.writeheader()
            w.writerows(summary_rows)
        (OUT_ROOT / "baseline_summary.json").write_text(json.dumps(full_summary, indent=2), encoding="utf-8")
        print(f"\nWrote {csv_out} and baseline_summary.json ({len(summary_rows)} scenarios)")
        for r in summary_rows:
            print(f"  {r['Scenario']:30s} FPS={r['AvgFPS']:6.1f} 1%={r['True1PctLowFPS']:5.1f} 0.1%={r['True01PctLowFPS']:5.1f} "
                  f"GPU={r['AvgGpuMs']:4.1f}ms GT={r['AvgGameMs']:4.1f}ms RT={r['AvgRenderMs']:4.1f}ms "
                  f"DC={r['AvgDrawCalls']:5.0f} Tri={r['AvgTriangles']/1000:5.0f}K "
                  f"DXGI_VRAM={r['DxgiVramMb']:6.0f}MB TexPool={r['TexPoolMb']:4.0f}MB RAM={r['ProcessRamMb']:5.0f}MB H33={r['Hitches33ms']}")


if __name__ == "__main__":
    main()

"""Phase 2 / 5 / 6 / 7 Environment Lab Reproducible Test Suite.

Runs controlled, identical-route vehicle sessions inside real UnrealEditor.exe -game on
/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab:
  1. weather_bench  : All 6 weather presets on identical route (steady-state, ZERO mid-run screenshots/profilegpu!)
  2. profile_bench  : WindowsMedium vs WindowsHigh (Lumen+VSM+VolFog) vs WindowsCinematic vs AndroidLow + Rain/Fog under Lumen
  3. traction_bench : Controlled 50->0 km/h braking across Dry, Damp, Wet, StandingWater + Decoupling Proof (Visual=Rain, Physics=Dry)
  4. visual_shots   : Clean beauty captures (hide_hud=True, disable_screen_messages=True) + profilegpu dumps for every preset & lighting mode

Outputs CSV, JSON, Unreal Insights (.utrace), nvidia-smi logs, and PNG screenshots under:
  D:/uegame/amityhorror/Saved/TricityCaptures/EnvironmentLab/
"""
import csv
import json
import math
import shutil
import subprocess
import sys
import time
from pathlib import Path

PROJECT = r"D:\uegame\amityhorror\amityhorror.uproject"
EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
MAP_URL = "/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab"
HERE = Path(__file__).resolve().parent
OUT_ROOT = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\EnvironmentLab")

sys.path.insert(0, str(HERE))
import vehicle_scenarios as vs


def get_corridor():
    lanes, nxt, roads = vs.load()
    win = vs.LAB_WINDOW_M
    in_win = [l for l in lanes.values() if all(vs.inside(p, win) for p in l["points"])]
    hw = lambda l: roads.get(l["road"], {}).get("highway")
    rb = lambda l: roads.get(l["road"], {}).get("roundabout") in (True, "True")
    best = None
    for l in in_win:
        if hw(l) != "tertiary" or rb(l):
            continue
        ids, pts, vmax, _ = vs.chain(lanes, nxt, l["id"], 220, prefer=("straight",), win=win)
        L = vs.length(pts)
        if L < 150:
            continue
        dev = vs.max_deviation_from_chord(pts)
        score = L - 20 * dev
        if dev < 6 and (best is None or score > best[0]):
            best = (score, ids, pts, vmax)
    _, ids, pts, vmax = best
    # Shorten straight slightly (~180 m) so 6 presets complete cleanly & briskly with full speed cruising
    pts_short, vmax_short = vs.truncate(pts, vmax, 175.0)
    return ids, pts_short, vs.profile(pts_short, vmax_short), pts, vmax


def make_env_sc(name, pts, v, cap_kph, weather, profile, traction="Dry", fps_cap=0,
                stop_s=2.0, settle_s=2.5, shots=(), events=(), profile_gpu_at_t=-1.0,
                hide_hud=False, wetness_ov=-1.0, puddle_ov=-1.0, blend_s=0.0):
    sc = vs.scenario(name, pts, v, cap=cap_kph, shots=shots, stop_s=stop_s, timeout_pad=10.0)
    sc["settle_s"] = settle_s
    sc["weather_preset"] = weather
    sc["weather_blend_s"] = blend_s
    sc["env_profile"] = profile
    sc["traction_mode"] = traction
    sc["fps_cap"] = fps_cap
    sc["profile_gpu_at_t"] = profile_gpu_at_t
    sc["hide_hud"] = hide_hud
    sc["disable_screen_messages"] = True
    if wetness_ov >= 0.0:
        sc["wetness_override"] = wetness_ov
    if puddle_ov >= 0.0:
        sc["puddle_override"] = puddle_ov
    if events:
        sc["events"] = [{"t": t, "type": ev} for t, ev in events]
    return sc


def parse_nvidia_smi(csv_path: Path):
    if not csv_path.exists():
        return {}
    gpu_util, mem_used, power = [], [], []
    with csv_path.open("r", encoding="utf-8", errors="ignore") as f:
        rdr = csv.reader(f)
        next(rdr, None)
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


def parse_profilegpu(log_path: Path):
    if not log_path.exists():
        return []
    lines = log_path.read_text(encoding="utf-8", errors="ignore").splitlines()
    blocks = []
    cur = None
    for ln in lines:
        if "LogRHI:" in ln and ("100.0%" in ln and "Scene" in ln):
            if cur:
                blocks.append(cur)
            cur = [ln.split("LogRHI:")[-1].strip()]
        elif cur is not None:
            if "LogRHI:" in ln and len(cur) < 55:
                cur.append(ln.split("LogRHI:")[-1].strip())
            elif "LogTricityDrive:" in ln:
                blocks.append(cur)
                cur = None
    if cur:
        blocks.append(cur)
    return blocks


def analyze_braking(samples):
    """Measure exact braking distance, stopping time, deceleration, slip & ABS during stop phase."""
    stop_samples = [s for s in samples if s.get("phase") == "stop"]
    if len(stop_samples) < 2:
        return {}
    s0 = stop_samples[0]
    v0_kph = float(s0.get("kph", 0.0))
    t0 = float(s0.get("t", 0.0))
    p0 = s0.get("loc", [0, 0, 0])
    rest = stop_samples[-1]
    for s in stop_samples:
        if abs(float(s.get("kph", 0.0))) < 1.0:
            rest = s
            break
    t1 = float(rest.get("t", t0))
    p1 = rest.get("loc", p0)
    dist_m = math.hypot(p1[0] - p0[0], p1[1] - p0[1]) / 100.0
    dt = max(0.01, t1 - t0)
    v0_mps = v0_kph / 3.6
    decel = v0_mps / dt
    abs_samples = sum(1 for s in stop_samples if s.get("t", 0) <= t1 and s.get("wheels_abs_active", 0) > 0)
    slip_samples = sum(1 for s in stop_samples if s.get("t", 0) <= t1 and s.get("wheels_slipping", 0) > 0)
    return {
        "speed_at_brake_kph": round(v0_kph, 2),
        "stopping_time_s": round(dt, 3),
        "braking_distance_m": round(dist_m, 2),
        "mean_decel_mps2": round(decel, 2),
        "mean_decel_g": round(decel / 9.80665, 3),
        "abs_active_samples": abs_samples,
        "wheel_slip_samples": slip_samples,
    }


def run_leg(leg_name, spec_obj, res="1600x900", trace=True, audio=False):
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
        EDITOR, PROJECT, MAP_URL,
        "-game", "-windowed", f"-ResX={rx}", f"-ResY={ry}",
        "-NoAmityStartMenu", "-TricityEnvDirector",
        f"-TricityDriveTest={str(spec_path.resolve()).replace(chr(92), '/')}",
        "-unattended", "-nosplash", "-noxgeshadercompile",
        "-LogCmds=LogTemp Warning,LogBlueprintUserMessages Warning",
        f"-abslog={str(log_path.resolve())}",
    ]
    if not audio:
        cmd.append("-nosound")
    if trace:
        cmd += ["-trace=cpu,gpu,frame,bookmark,loadtime,rhimemory", f"-tracefile={str(trace_path.resolve())}"]

    print(f"[{leg_name}] Launching ({len(spec_obj['scenarios'])} scenarios) ...")
    t0 = time.time()
    proc = subprocess.Popen(cmd)
    try:
        proc.wait(timeout=420)
    except subprocess.TimeoutExpired:
        print(f"[{leg_name}] Timeout, terminating")
        proc.kill()
    finally:
        smi.terminate()
    dt = time.time() - t0
    print(f"[{leg_name}] Finished rc={proc.returncode} in {dt:.1f}s")
    return leg_dir, log_path, gpu_csv, trace_path


def extract_rows(leg_name, raw, smi_stats):
    rows = []
    for sc in raw.get("scenarios", []):
        fs = sc.get("frame_stats", {})
        row = {
            "Leg": leg_name,
            "Scenario": sc.get("name"),
            "WeatherPreset": sc.get("weather_preset", ""),
            "EnvProfile": sc.get("env_profile", ""),
            "TractionMode": sc.get("traction_mode", ""),
            "FpsCap": sc.get("fps_cap", 0),
            "Frames": sc.get("frames", 0),
            "PathCompleted": sc.get("path_completed", False),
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
            "ShaderCompileFrames": fs.get("shader_compile_frames", 0),
            "DxgiVramMb": round(fs.get("dxgi_vram_used_mb", 0.0), 1),
            "TexPoolMb": round(fs.get("tex_pool_used_mb", 0.0), 1),
            "ProcessRamMb": round(fs.get("process_ram_mb", 0.0), 1),
            "SmiVramAvgMiB": smi_stats.get("smi_vram_avg_mib", 0.0),
            "SmiGpuUtilAvgPct": smi_stats.get("smi_gpu_util_avg_pct", 0.0),
        }
        rows.append((row, sc))
    return rows


def main():
    only = set(sys.argv[1:]) if len(sys.argv) > 1 else {"weather_bench", "profile_bench", "traction_bench", "visual_shots"}
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    _, pts, v, full_pts, _ = get_corridor()
    brake_pts, _ = vs.truncate(full_pts, full_pts, 130.0)

    specs = {
        # 1. Clean steady-state 6-preset route benchmark (ZERO screenshots/profilegpu inside!)
        "weather_bench": {
            "label": "six_weather_presets_windows_medium_uncapped",
            "warmup_s": 10.0,
            "scenarios": [
                make_env_sc("W1_ClearSummerDay", pts, v, 45, "ClearSummerDay", "WindowsMedium", "Dry", fps_cap=0),
                make_env_sc("W2_DrySummerHaze", pts, v, 45, "DrySummerHaze", "WindowsMedium", "Dry", fps_cap=0),
                make_env_sc("W3_OvercastMonsoon", pts, v, 45, "OvercastMonsoon", "WindowsMedium", "Damp", fps_cap=0),
                make_env_sc("W4_ActiveMonsoonRain", pts, v, 45, "ActiveMonsoonRain", "WindowsMedium", "Wet", fps_cap=0),
                make_env_sc("W5_WinterFog", pts, v, 45, "WinterFog", "WindowsMedium", "Damp", fps_cap=0),
                make_env_sc("W6_GoldenHourEvening", pts, v, 45, "GoldenHourEvening", "WindowsMedium", "Dry", fps_cap=0),
            ],
        },
        # 2. Clean steady-state lighting & platform profile comparison (Medium vs High Lumen vs Cinematic vs AndroidLow)
        "profile_bench": {
            "label": "platform_and_lumen_profiles_uncapped",
            "warmup_s": 10.0,
            "scenarios": [
                make_env_sc("P1_WinMed_Clear", pts, v, 45, "ClearSummerDay", "WindowsMedium", "Dry", fps_cap=0),
                make_env_sc("P2_WinHigh_Clear_Lumen", pts, v, 45, "ClearSummerDay", "WindowsHigh", "Dry", fps_cap=0),
                make_env_sc("P3_WinCin_Clear_Lumen", pts, v, 45, "ClearSummerDay", "WindowsCinematic", "Dry", fps_cap=0),
                make_env_sc("P4_AndroidLow_Clear", pts, v, 45, "ClearSummerDay", "AndroidLow", "Dry", fps_cap=0),
                make_env_sc("P5_WinHigh_MonsoonRain", pts, v, 45, "ActiveMonsoonRain", "WindowsHigh", "Wet", fps_cap=0),
                make_env_sc("P6_WinHigh_WinterFog", pts, v, 45, "WinterFog", "WindowsHigh", "Damp", fps_cap=0),
                make_env_sc("P7_AndroidLow_MonsoonRain", pts, v, 45, "ActiveMonsoonRain", "AndroidLow", "Wet", fps_cap=0),
            ],
        },
        # 3. Chaos Vehicle dry vs wet braking + visual/physical decoupling proof (50 -> 0 km/h)
        "traction_bench": {
            "label": "chaos_dry_vs_wet_braking",
            "warmup_s": 8.0,
            "scenarios": [
                make_env_sc("T1_Dry_VisualDry", brake_pts, [50.0] * len(brake_pts), 50, "ClearSummerDay", "WindowsMedium", "Dry", fps_cap=60, stop_s=6.0),
                make_env_sc("T2_Damp_VisualOvercast", brake_pts, [50.0] * len(brake_pts), 50, "OvercastMonsoon", "WindowsMedium", "Damp", fps_cap=60, stop_s=6.0),
                make_env_sc("T3_Wet_VisualRain", brake_pts, [50.0] * len(brake_pts), 50, "ActiveMonsoonRain", "WindowsMedium", "Wet", fps_cap=60, stop_s=6.0),
                make_env_sc("T4_StandingWater_VisualRain", brake_pts, [50.0] * len(brake_pts), 50, "ActiveMonsoonRain", "WindowsMedium", "StandingWater", fps_cap=60, stop_s=7.0),
                make_env_sc("T5_Decoupling_VisualRain_PhysDry", brake_pts, [50.0] * len(brake_pts), 50, "ActiveMonsoonRain", "WindowsMedium", "Dry", fps_cap=60, stop_s=6.0, wetness_ov=0.96, puddle_ov=0.88),
            ],
        },
        # 4. Clean screenshots (all 6 weather presets, Medium vs Lumen, AndroidLow, transition) + profilegpu dumps
        "visual_shots": {
            "label": "environment_lab_screenshots_and_profilegpu",
            "warmup_s": 10.0,
            "scenarios": [
                make_env_sc("S1_ClearSummerDay_Med", pts[:45], v[:45], 40, "ClearSummerDay", "WindowsMedium", "Dry", fps_cap=60,
                            stop_s=0.5, settle_s=2.0, shots=[(4.5, "view")], profile_gpu_at_t=5.5, hide_hud=True),
                make_env_sc("S2_ClearSummerDay_LumenHigh", pts[:45], v[:45], 40, "ClearSummerDay", "WindowsHigh", "Dry", fps_cap=60,
                            stop_s=0.5, settle_s=2.5, shots=[(4.5, "view")], profile_gpu_at_t=5.5, hide_hud=True),
                make_env_sc("S3_DrySummerHaze_LumenHigh", pts[:45], v[:45], 40, "DrySummerHaze", "WindowsHigh", "Dry", fps_cap=60,
                            stop_s=0.5, settle_s=2.5, shots=[(4.5, "view")], hide_hud=True),
                make_env_sc("S4_OvercastMonsoon_LumenHigh", pts[:45], v[:45], 40, "OvercastMonsoon", "WindowsHigh", "Damp", fps_cap=60,
                            stop_s=0.5, settle_s=2.5, shots=[(4.5, "view")], hide_hud=True),
                make_env_sc("S5_ActiveMonsoonRain_LumenHigh", pts[:45], v[:45], 42, "ActiveMonsoonRain", "WindowsHigh", "Wet", fps_cap=60,
                            stop_s=0.5, settle_s=3.0, shots=[(5.0, "view")], events=[(4.0, "thunder")], profile_gpu_at_t=6.0, hide_hud=True),
                make_env_sc("S6_WinterFog_LumenHigh", pts[:45], v[:45], 38, "WinterFog", "WindowsHigh", "Damp", fps_cap=60,
                            stop_s=0.5, settle_s=2.5, shots=[(4.5, "view")], profile_gpu_at_t=5.5, hide_hud=True),
                make_env_sc("S7_GoldenHourEvening_LumenHigh", pts[:45], v[:45], 40, "GoldenHourEvening", "WindowsHigh", "Dry", fps_cap=60,
                            stop_s=0.5, settle_s=2.5, shots=[(4.5, "view")], hide_hud=True),
                make_env_sc("S8_AndroidLow_Clear", pts[:45], v[:45], 40, "ClearSummerDay", "AndroidLow", "Dry", fps_cap=60,
                            stop_s=0.5, settle_s=2.0, shots=[(4.5, "view")], hide_hud=True),
                make_env_sc("S9_HudVerify_MonsoonRain", pts[:45], v[:45], 42, "ActiveMonsoonRain", "WindowsHigh", "Wet", fps_cap=0,
                            stop_s=0.5, settle_s=2.5, shots=[(4.5, "hud")], hide_hud=False),
                make_env_sc("S10_Transition_RainToClear", pts[:65], v[:65], 40, "ClearSummerDay", "WindowsHigh", "Damp", fps_cap=60,
                            stop_s=0.5, settle_s=0.5, shots=[(2.5, "blend"), (7.5, "drying")], hide_hud=True, blend_s=5.0),
            ],
        },
    }

    shots_dir = OUT_ROOT / "Screenshots"
    shots_dir.mkdir(parents=True, exist_ok=True)

    for leg_name in ("weather_bench", "profile_bench", "traction_bench", "visual_shots"):
        if leg_name not in only:
            continue
        use_audio = (leg_name == "visual_shots")
        leg_dir, log_path, gpu_csv, trace_path = run_leg(
            leg_name, specs[leg_name], res="1600x900", trace=(leg_name in ("weather_bench", "profile_bench")), audio=use_audio
        )
        # Copy screenshots cleanly into EnvironmentLab/Screenshots/
        for png in (leg_dir / "shots").glob("*.png"):
            shutil.copy2(png, shots_dir / png.name)

    # Always merge all available completed legs into the master CSV & JSON report
    all_rows = []
    full_report = {"legs": {}, "braking": {}}
    for leg_name in ("weather_bench", "profile_bench", "traction_bench", "visual_shots"):
        leg_dir = OUT_ROOT / leg_name
        raw_path = leg_dir / "raw_results.json"
        if not raw_path.exists():
            continue
        raw = json.loads(raw_path.read_text(encoding="utf-8"))
        smi_stats = parse_nvidia_smi(leg_dir / "nvidia_smi.csv")
        pgpu = parse_profilegpu(leg_dir / "game.log")
        trace_path = leg_dir / f"{leg_name}.utrace"
        leg_rows = extract_rows(leg_name, raw, smi_stats)
        full_report["legs"][leg_name] = {
            "smi": smi_stats,
            "trace_file": str(trace_path) if trace_path.exists() else None,
            "profilegpu_blocks": pgpu,
            "scenarios": [],
        }
        for row, sc in leg_rows:
            all_rows.append(row)
            entry = {"metrics": row, "hitch_events": sc.get("hitch_events", [])}
            if leg_name == "traction_bench":
                brk = analyze_braking(sc.get("samples", []))
                entry["braking"] = brk
                full_report["braking"][sc["name"]] = brk
            if sc.get("name") == "S10_Transition_RainToClear":
                samps = sc.get("samples", [])
                entry["transition_wetness_curve"] = [
                    {"t": s.get("t"), "road_wetness": round(s.get("road_wetness", 0.0), 4),
                     "puddle_intensity": round(s.get("puddle_intensity", 0.0), 4)}
                    for s in samps
                ]
            full_report["legs"][leg_name]["scenarios"].append(entry)

    if all_rows:
        csv_out = OUT_ROOT / "environment_lab_benchmarks.csv"
        with csv_out.open("w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=list(all_rows[0].keys()))
            w.writeheader()
            w.writerows(all_rows)
        (OUT_ROOT / "environment_lab_report.json").write_text(json.dumps(full_report, indent=2), encoding="utf-8")
        print(f"\n=== WRITTEN {csv_out} ({len(all_rows)} rows) ===")
        for r in all_rows:
            print(f"  [{r['Leg']:14s}] {r['Scenario']:32s} FPS={r['AvgFPS']:6.1f} 1%={r['True1PctLowFPS']:5.1f} 0.1%={r['True01PctLowFPS']:5.1f} "
                  f"GPU={r['AvgGpuMs']:4.1f}ms GT={r['AvgGameMs']:4.1f}ms RT={r['AvgRenderMs']:4.1f}ms "
                  f"DC={r['AvgDrawCalls']:5.0f} Tri={r['AvgTriangles']/1000:5.0f}K VRAM={r['DxgiVramMb']:5.0f}MB H33={r['Hitches33ms']}")
    if full_report["braking"]:
        print("\n=== CHAOS DRY VS WET BRAKING TELEMETRY (50 -> 0 km/h) ===")
        for name, b in full_report["braking"].items():
            print(f"  {name:36s} v0={b.get('speed_at_brake_kph')} kph | dist={b.get('braking_distance_m')} m | "
                  f"t={b.get('stopping_time_s')} s | decel={b.get('mean_decel_mps2')} m/s^2 ({b.get('mean_decel_g')} g) | "
                  f"ABS={b.get('abs_active_samples')} Slip={b.get('wheel_slip_samples')}")


if __name__ == "__main__":
    main()

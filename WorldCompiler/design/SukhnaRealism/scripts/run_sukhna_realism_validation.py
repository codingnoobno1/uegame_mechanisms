"""Sukhna Lake Level 2 — Automated 1080p Controlled A-F Benchmarks, 8 Fixed-Camera Comparisons,
6 Weather/Lighting Profiles, GPU-Culling Cost Benchmark, 15-Scenario Regression & Fingerprint Check.

Runs strictly isolated standalone GPU `-game` sessions at 1920x1080 (`-ResX=1920 -ResY=1080`):
  1. Suite `ab`: Controlled Progressive Stage A -> F Benchmarks (BOTH 60 FPS capped AND Uncapped!)
                 + Vegetation Density Tiers (Low / Med / High)
                 + GPU Landscape Culling Workaround Cost Benchmark (EnableGPUCulling=0 vs 1, High, AndroidLow)
                 + Explicit separation of PNG screenshot-write frames vs actual gameplay frame times!
  2. Suite `views`: 8 Fixed-Camera Realism Comparisons (matching User Photos 1, 2, 3 + Chef Lakeview,
                    Boating & Jetties, Lake Club, Garden of Silence, Aerial Pilot Overview)
                    + 6 Lighting/Weather Profiles (Morning, Afternoon, Sunset, Winter Mist, Monsoon, Night)
  3. Suite `regression`: Full 15-Scenario Task 4 & Task 5 Driving/Walking/Recovery Regression Suite
                         on `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism`
  4. Suite `fingerprints`: Byte-for-byte SHA-256 verification of all 13 protected baseline files + ADB device check!

Usage:
  python run_sukhna_realism_validation.py --suite all
"""
import argparse
import hashlib
import json
import math
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parents[3]  # D:/uegame/amityhorror/WorldCompiler
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "design" / "SukhnaStabilization" / "scripts"))
import run_sukhna_stab_validation as stab_val

PROJECT = r"D:\uegame\amityhorror\amityhorror.uproject"
EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
STAB_MAP = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab"
REALISM_MAP = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism"
OUT_ROOT = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\SukhnaRealism")
DESIGN_DIR = HERE / "design" / "SukhnaRealism"
DATA_DIR = DESIGN_DIR / "data"
M = 100.0


def _launch_ue(map_url, spec_path, label, timeout_s=720):
    cmd = [
        EDITOR, PROJECT, map_url,
        "-game", "-windowed", "-ResX=1920", "-ResY=1080",
        "-unattended", "-nop4", "-nosplash", "-noxgeshadercompile",
        "-TricityEnvDirector",
        f"-TricityDriveTest={spec_path}",
    ]
    print(f"\n[{label}] Launching 1920x1080 standalone -game on {map_url}...")
    res = subprocess.run(cmd, timeout=timeout_s)
    print(f"[{label}] Exit code: {res.returncode}")
    out_dir = Path(json.loads(Path(spec_path).read_text(encoding="utf-8"))["out_dir"])
    raw = out_dir / "raw_results.json"
    if not raw.exists():
        raise RuntimeError(f"Missing telemetry output: {raw}")
    return raw


def _make_pilot_bench_route():
    """Consistent 240 m Sarovar Path -> Sukhna Roundabout -> Main Entrance Pilot driving corridor."""
    routes = stab_val._find_routes()
    sar_pts = routes["sarovar"]
    sar_name = routes["sarovar_name"]
    pts = stab_val._resample_3d(sar_pts, step=3.5, max_len_m=240.0)
    a, b = pts[0], pts[min(2, len(pts) - 1)]
    yaw_ue = -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    start_ue = [round(a[0] * M, 1), round(-a[1] * M, 1), round((a[2] + 0.55) * M, 1)]
    path_ue = [[round(p[0] * M, 1), round(-p[1] * M, 1), 42.0] for p in pts[1:]]
    return start_ue, round(yaw_ue, 2), path_ue, sar_name


def _extract_perf(sc):
    fs = sc.get("frame_stats", {})
    hitches = sc.get("hitch_events", [])
    shot_hitches = sum(1 for h in hitches if h.get("during_screenshot"))
    gp_hitches = sum(1 for h in hitches if not h.get("during_screenshot"))
    return {
        "name": sc["name"],
        "fps_cap": sc.get("fps_cap"),
        "env_profile": sc.get("env_profile"),
        "frames": int(sc.get("frames", 0)),
        "screenshot_write_frames": int(fs.get("screenshot_write_frames", 0)),
        "avg_fps_all": round(float(fs.get("avg_fps", 0.0)), 1),
        "gameplay_avg_fps": round(float(fs.get("gameplay_avg_fps", fs.get("avg_fps", 0.0))), 1),
        "gameplay_1pct_low_fps": round(float(fs.get("gameplay_1pct_low_fps", fs.get("true_1pct_low_fps", 0.0))), 1),
        "gameplay_p99_ms": round(float(fs.get("gameplay_wall_ms_p99", fs.get("wall_frame_ms_p99", 0.0))), 2),
        "gameplay_max_ms": round(float(fs.get("gameplay_wall_ms_max", fs.get("wall_frame_ms_max", 0.0))), 2),
        "wall_max_ms_incl_shot": round(float(fs.get("wall_frame_ms_max", 0.0)), 2),
        "gameplay_hitches_gt_33ms": int(fs.get("gameplay_hitches_over_33ms", gp_hitches)),
        "gameplay_hitches_gt_50ms": int(fs.get("gameplay_hitches_over_50ms", 0)),
        "shot_write_hitches_gt_33ms": int(shot_hitches),
        "gpu_ms_avg": round(float(fs.get("gpu_ms_avg", 0.0)), 2),
        "game_ms_avg": round(float(fs.get("game_ms_avg", 0.0)), 2),
        "render_ms_avg": round(float(fs.get("render_ms_avg", 0.0)), 2),
        "draw_calls_avg": round(float(fs.get("draw_calls_avg", 0.0)), 1),
        "draw_calls_max": int(fs.get("draw_calls_max", 0)),
        "triangles_avg": int(fs.get("triangles_avg", 0)),
        "vram_mb": round(float(fs.get("dxgi_vram_used_mb", 0.0)), 1),
        "ram_mb": round(float(fs.get("process_ram_mb", 0.0)), 1),
        "shader_compile_frames": int(fs.get("shader_compile_frames", 0)),
        "wp_incomplete_frames": int(fs.get("wp_incomplete_frames", 0)),
        "chassis_hits": int(sc.get("total_chassis_hits", 0)),
    }


def run_ab_and_gpucull_benchmarks(eval_only=False):
    """Run controlled Stage A -> F benchmarks (60-cap & uncapped) + Vegetation Density + GPU-Culling Cost."""
    start_ue, yaw_ue, path_ue, sar_name = _make_pilot_bench_route()

    def _sc(name, fps_cap, hide_tags=None, env_profile="WindowsMedium", console_cmds=None, take_shot=True):
        d = {
            "name": name,
            "start": start_ue,
            "yaw": yaw_ue,
            "settle_s": 2.5,
            "duration_s": 14.0,
            "stop_s": 1.5,
            "path": path_ue,
            "weather_preset": "ClearSummerDay",
            "env_profile": env_profile,
            "traction_mode": "Dry",
            "fps_cap": fps_cap,
            "hide_hud": True,
            "disable_screen_messages": True,
            "shots": [{"t": 9.0, "name": name}] if take_shot else [],
            "console_cmds": console_cmds or [],
            "hide_actor_tags": hide_tags or [],
        }
        return d

    # 1. Stage A (Stabilized Baseline Map) — 60-cap & Uncapped
    dir_a = OUT_ROOT / "Bench_StageA_Baseline"
    dir_a.mkdir(parents=True, exist_ok=True)
    spec_a = dir_a / "spec.json"
    spec_a.write_text(json.dumps({
        "label": "SukhnaRealism_StageA_StabilizedBaseline",
        "out_dir": str(dir_a),
        "warmup_s": 6.0,
        "block_physical_input": True,
        "scenarios": [
            _sc("A_Baseline_Stab_60cap", 60, take_shot=True),
            _sc("A_Baseline_Stab_Uncapped", 0, take_shot=False),
        ],
    }, indent=2), encoding="utf-8")

    # 2. Stages B, C (Low/Med/High Density), D, E, F on Realism Map — 60-cap & Uncapped
    dir_bf = OUT_ROOT / "Bench_StagesBtoF_Realism"
    dir_bf.mkdir(parents=True, exist_ok=True)
    spec_bf = dir_bf / "spec.json"
    stage_defs = [
        ("B_MaterialsOnly",  ["RealismVeg", "RealismStreet", "RealismLandmark"]),
        ("C1_VegLow",        ["VegTier1", "VegTier2", "RealismStreet", "RealismLandmark"]),
        ("C2_VegMed",        ["VegTier2", "RealismStreet", "RealismLandmark"]),
        ("C3_VegHigh",       ["RealismStreet", "RealismLandmark"]),
        ("D_PlusStreet",     ["RealismLandmark"]),
        ("E_PlusLandmarks",  ["RealismAudio"]),
        ("F_CompletePilot",  []),
    ]
    sc_bf = []
    for sname, htags in stage_defs:
        sc_bf.append(_sc(f"{sname}_60cap", 60, hide_tags=htags, take_shot=True))
        sc_bf.append(_sc(f"{sname}_Uncapped", 0, hide_tags=htags, take_shot=False))
    spec_bf.write_text(json.dumps({
        "label": "SukhnaRealism_StagesBtoF_ControlledAB",
        "out_dir": str(dir_bf),
        "warmup_s": 7.0,
        "block_physical_input": True,
        "scenarios": sc_bf,
    }, indent=2), encoding="utf-8")

    # 3. GPU Landscape Culling Workaround Cost + Profile Matrix on Realism Map (Uncapped!)
    dir_gc = OUT_ROOT / "Bench_GPUCulling_And_Profiles"
    dir_gc.mkdir(parents=True, exist_ok=True)
    spec_gc = dir_gc / "spec.json"
    spec_gc.write_text(json.dumps({
        "label": "SukhnaRealism_GPUCullingCost_Profiles",
        "out_dir": str(dir_gc),
        "warmup_s": 6.0,
        "block_physical_input": True,
        "scenarios": [
            _sc("GPUCull_WinMed_WorkaroundOff_Uncapped", 0, env_profile="WindowsMedium",
                console_cmds=["landscape.EnableGPUCulling 0"], take_shot=True),
            _sc("GPUCull_WinMed_GPUOn_BugCheck_Uncapped", 0, env_profile="WindowsMedium",
                console_cmds=["landscape.EnableGPUCulling 1"], take_shot=True),
            _sc("Profile_WinHigh_VSM_Uncapped", 0, env_profile="WindowsHigh",
                console_cmds=["landscape.EnableGPUCulling 0"], take_shot=True),
            _sc("Profile_AndroidLow_DesktopSim_Uncapped", 0, env_profile="AndroidLow",
                console_cmds=["landscape.EnableGPUCulling 0"], take_shot=True),
        ],
    }, indent=2), encoding="utf-8")

    if not eval_only:
        _launch_ue(STAB_MAP, spec_a, "StageA_Baseline")
        _launch_ue(REALISM_MAP, spec_bf, "StagesBtoF_Realism", timeout_s=900)
        _launch_ue(REALISM_MAP, spec_gc, "GPUCulling_Profiles")

    # Aggregate clean JSON tables
    raw_a = json.loads((dir_a / "raw_results.json").read_text(encoding="utf-8"))
    raw_bf = json.loads((dir_bf / "raw_results.json").read_text(encoding="utf-8"))
    raw_gc = json.loads((dir_gc / "raw_results.json").read_text(encoding="utf-8"))

    ab_rows = [_extract_perf(s) for s in raw_a.get("scenarios", [])] + [_extract_perf(s) for s in raw_bf.get("scenarios", [])]
    gc_rows = [_extract_perf(s) for s in raw_gc.get("scenarios", [])]

    report = {
        "route_road": sar_name,
        "viewport": raw_bf.get("environment", {}).get("viewport"),
        "gpu": raw_bf.get("environment", {}).get("gpu_adapter"),
        "stages_a_to_f": ab_rows,
        "gpu_culling_and_profiles": gc_rows,
    }
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    (DATA_DIR / "ab_and_gpucull_benchmarks.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print("\n=== STAGE A -> F CONTROLLED BENCHMARKS (1920x1080) ===")
    for r in ab_rows:
        print(f"  {r['name']:28s} gpFPS={r['gameplay_avg_fps']:5.1f} 1%={r['gameplay_1pct_low_fps']:5.1f} "
              f"GPU={r['gpu_ms_avg']:5.2f}ms DC={r['draw_calls_avg']:6.1f} Tris={r['triangles_avg']:9d} "
              f"VRAM={r['vram_mb']:6.1f}MB gpH33={r['gameplay_hitches_gt_33ms']} shotH33={r['shot_write_hitches_gt_33ms']}")
    print("\n=== GPU LANDSCAPE CULLING & PROFILES ===")
    for r in gc_rows:
        print(f"  {r['name']:42s} gpFPS={r['gameplay_avg_fps']:5.1f} GPU={r['gpu_ms_avg']:5.2f}ms "
              f"DC={r['draw_calls_avg']:6.1f} VRAM={r['vram_mb']:6.1f}MB")
    return report


def run_8cameras_and_6weathers(eval_only=False):
    """Capture 8 Fixed-Camera Realism Views (matching User Photos 1, 2, 3 + key Sukhna landmarks)
    + 6 Lighting/Weather Profiles (Morning, Afternoon, Sunset, Winter Mist, Monsoon, Night) at 1920x1080!"""
    def _ue(x, y, z):
        return [round(x * M, 1), round(-y * M, 1), round(z * M, 1)]

    # Carefully aligned fixed-camera viewpoints matching the 3 real reference photos + 5 landmark viewpoints
    views = [
        # --- 8 FIXED-CAMERA REALISM COMPARISONS ---
        # Cam 1: EXACT match to User Photo 1 (Looking EAST->WEST along curving Sukhna Promenade into sunset: dark deck & palms LEFT, raised river-cobble bench lip LEFT-CENTER, vivid emerald terraced bund & golden reflective lake RIGHT!)
        {"name": "Cam01_PromenadeBund_Photo1Match", "loc": _ue(7464.0, 10638.0, 57.4), "look_at": _ue(7225.0, 10785.0, 55.2),
         "fov": 66.0, "settle_s": 3.5, "measure_s": 2.0, "weather_preset": "GoldenHourEvening", "env_profile": "WindowsMedium", "fps_cap": 0},
        # Cam 2: EXACT match to User Photo 2 (Dead-center on Sarovar Path organic flowering median hedge looking straight down twin-arm Y-lamps, B&W painted kerbs, lush leafy avenues, and emerald Chandigarh Map board left!)
        {"name": "Cam02_SarovarBoulevard_Photo2Match", "loc": _ue(6145.0, 11009.0, 60.5), "look_at": _ue(6265.0, 11099.0, 59.8),
         "fov": 64.0, "settle_s": 3.5, "measure_s": 2.0, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        # Cam 3: EXACT match to User Photo 3 (Unobstructed open Main Entrance Plaza concrete+pebble slab grid, dark Sukhna Lake directory monolith left-center, circular river-cobble planters, towering heritage tree, calm lake & Shivalik hills right!)
        {"name": "Cam03_EntrancePlaza_Photo3Match", "loc": _ue(6642.0, 11534.0, 58.8), "look_at": _ue(6676.0, 11562.0, 58.2),
         "fov": 68.0, "settle_s": 3.5, "measure_s": 2.0, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        # Cam 4: Chef Lakeview / Main Commercial Complex + Food Court + Kiosks Chandigarh Modernist Facade
        {"name": "Cam04_ChefLakeview_Complex", "loc": _ue(6678.0, 11548.0, 58.9), "look_at": _ue(6631.0, 11588.0, 60.0),
         "fov": 70.0, "settle_s": 3.0, "measure_s": 2.0, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        # Cam 5: Waterfront Boating Area, Ticket Booth, Timber Boarding Jetties, Colorful Pedal/Row Boats & Interpretation Centre!
        {"name": "Cam05_BoatingJetties_Shore", "loc": _ue(6692.0, 11548.0, 56.6), "look_at": _ue(6748.0, 11526.0, 53.6),
         "fov": 68.0, "settle_s": 3.0, "measure_s": 2.0, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        # Cam 6: Chandigarh Lake Club (Le Corbusier) & Paved Asphalt Visitor Parking Lot
        {"name": "Cam06_LakeClub_Parking", "loc": _ue(6568.0, 11632.0, 61.5), "look_at": _ue(6618.0, 11668.0, 59.2),
         "fov": 70.0, "settle_s": 3.0, "measure_s": 2.0, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        # Cam 7: Garden of Silence Amphitheater & Golden Buddha Canopy (unobstructed past perimeter trees, luminous travertine + warm canopy glow!)
        {"name": "Cam07_GardenOfSilence", "loc": _ue(8534.5, 10846.8, 60.8), "look_at": _ue(8561.0, 10853.0, 58.6),
         "fov": 68.0, "settle_s": 3.5, "measure_s": 2.0, "weather_preset": "GoldenHourEvening", "env_profile": "WindowsMedium", "fps_cap": 0},
        # Cam 8: Elevated 300x300m Main Entrance Pilot Aerial Overview
        {"name": "Cam08_Pilot_AerialOverview", "loc": _ue(6460.0, 11410.0, 128.0), "look_at": _ue(6710.0, 11560.0, 55.0),
         "fov": 66.0, "settle_s": 3.5, "measure_s": 2.0, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},

        # --- 6 LIGHTING & WEATHER PROFILES (Unobstructed panoramic Plaza + Leafy Planters + Palms + Lake + Shivalik Hills!) ---
        {"name": "Weather01_Morning", "loc": _ue(6646.0, 11536.0, 59.4), "look_at": _ue(6735.0, 11562.0, 56.0),
         "fov": 68.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0,
         "console_cmds": ["tricity.time 6.25"]},
        {"name": "Weather02_Afternoon", "loc": _ue(6646.0, 11536.0, 59.4), "look_at": _ue(6735.0, 11562.0, 56.0),
         "fov": 68.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0,
         "console_cmds": ["tricity.time 13.5"]},
        {"name": "Weather03_Sunset", "loc": _ue(7464.0, 10638.0, 57.4), "look_at": _ue(7225.0, 10785.0, 55.2),
         "fov": 66.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "GoldenHourEvening", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "Weather04_WinterMist", "loc": _ue(6646.0, 11536.0, 59.4), "look_at": _ue(6735.0, 11562.0, 56.0),
         "fov": 68.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "WinterFog", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "Weather05_MonsoonRain", "loc": _ue(6646.0, 11536.0, 59.4), "look_at": _ue(6735.0, 11562.0, 56.0),
         "fov": 68.0, "settle_s": 3.5, "measure_s": 1.5, "weather_preset": "ActiveMonsoonRain", "env_profile": "WindowsMedium", "fps_cap": 0,
         "console_cmds": ["tricity.wetness 0.92 0.78"]},
        {"name": "Weather06_Night", "loc": _ue(6145.0, 11009.0, 60.5), "look_at": _ue(6265.0, 11099.0, 59.8),
         "fov": 64.0, "settle_s": 3.5, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0,
         "console_cmds": ["tricity.time 21.5"]},
    ]

    # Also capture the exact 3 Photo-matched fixed cameras on STABILIZED baseline map for Before vs After Realism comparison!
    dir_real = OUT_ROOT / "Views_Realism_8Cam_6Weather"
    dir_real.mkdir(parents=True, exist_ok=True)
    spec_real = dir_real / "spec.json"
    spec_real.write_text(json.dumps({
        "label": "SukhnaRealism_8Cameras_6Weathers",
        "out_dir": str(dir_real),
        "warmup_s": 6.0,
        "probe_only": True,
        "views": views,
    }, indent=2), encoding="utf-8")

    dir_before = OUT_ROOT / "Views_Stabilized_BeforeRealism"
    dir_before.mkdir(parents=True, exist_ok=True)
    spec_before = dir_before / "spec.json"
    spec_before.write_text(json.dumps({
        "label": "SukhnaStab_BeforeRealism_3Cameras",
        "out_dir": str(dir_before),
        "warmup_s": 6.0,
        "probe_only": True,
        "views": views[:3],
    }, indent=2), encoding="utf-8")

    if not eval_only:
        _launch_ue(REALISM_MAP, spec_real, "Realism_8Cam_6Weather", timeout_s=720)
        _launch_ue(STAB_MAP, spec_before, "Stab_Before_3Cam", timeout_s=420)

    raw_v = json.loads((dir_real / "raw_results.json").read_text(encoding="utf-8"))
    summary_v = []
    for v in raw_v.get("views", []):
        st = v.get("stats", {})
        summary_v.append({
            "name": v["name"],
            "avg_fps": round(float(st.get("avg_fps", 0.0)), 1),
            "gpu_ms_avg": round(float(st.get("gpu_ms_avg", 0.0)), 2),
            "draw_calls_avg": round(float(st.get("draw_calls_avg", 0.0)), 1),
            "triangles_avg": int(st.get("triangles_avg", 0)),
            "vram_mb": round(float(st.get("dxgi_vram_used_mb", 0.0)), 1),
        })
    (DATA_DIR / "views_8cam_6weather_summary.json").write_text(json.dumps({"views": summary_v}, indent=2), encoding="utf-8")
    print("\n=== 8 FIXED CAMERAS + 6 WEATHER PROFILES SUMMARY ===")
    for r in summary_v:
        print(f"  {r['name']:36s} FPS={r['avg_fps']:5.1f} GPU={r['gpu_ms_avg']:5.2f}ms DC={r['draw_calls_avg']:6.1f} VRAM={r['vram_mb']:6.1f}MB")
    return summary_v


def run_15scenario_regression(eval_only=False):
    """Re-run ALL 15 verified Task 4 & Task 5 driving/walking/recovery scenarios on Tricity_SukhnaLake_Realism!"""
    routes = stab_val._find_routes()
    old_out = stab_val.OUT_ROOT
    stab_val.OUT_ROOT = OUT_ROOT
    try:
        spec_t4, dir_t4 = stab_val.build_task4_spec(routes)
        spec_t5, dir_t5 = stab_val.build_task5_spec(routes)
    finally:
        stab_val.OUT_ROOT = old_out

    for sp in (spec_t4, spec_t5):
        j = json.loads(Path(sp).read_text(encoding="utf-8"))
        j["label"] = j.get("label", "") + "_RealismRegression"
        Path(sp).write_text(json.dumps(j, indent=2), encoding="utf-8")

    if not eval_only:
        _launch_ue(REALISM_MAP, spec_t4, "Realism_Regression_Task4", timeout_s=720)
        _launch_ue(REALISM_MAP, spec_t5, "Realism_Regression_Task5", timeout_s=720)

    old_data_dir = stab_val.DATA_DIR
    stab_val.DATA_DIR = DATA_DIR
    try:
        s4 = stab_val.evaluate_results(dir_t4 / "raw_results.json", "regression_task4_realism")
        s5 = stab_val.evaluate_results(dir_t5 / "raw_results.json", "regression_task5_realism")
    finally:
        stab_val.DATA_DIR = old_data_dir
    return s4, s5


def verify_protected_fingerprints_and_adb():
    """Verify byte-for-byte integrity of all 13 protected baseline files + inspect connected Android ADB devices."""
    fp_path = DATA_DIR / "baseline_fingerprints.json"
    base = json.loads(fp_path.read_text(encoding="utf-8"))
    results = []
    all_ok = True
    proj_root = Path(r"D:\uegame\amityhorror")
    entries = base.get("fingerprints") or base.get("protected_files") or []
    for entry in entries:
        p = Path(entry["path"])
        if not p.is_absolute():
            p = proj_root / p
        if not p.exists():
            results.append({"path": entry["path"], "match": False, "reason": "MISSING"})
            all_ok = False
            continue
        h = hashlib.sha256(p.read_bytes()).hexdigest()
        ok = (h == entry["sha256"])
        if not ok:
            all_ok = False
        results.append({"path": entry["path"], "match": ok, "expected": entry["sha256"][:16], "actual": h[:16]})

    # Honest physical Android ADB check
    adb_status = {"adb_available": False, "connected_devices": []}
    try:
        r = subprocess.run(["adb", "devices"], capture_output=True, text=True, timeout=5)
        adb_status["adb_available"] = (r.returncode == 0)
        lines = [l.strip() for l in r.stdout.splitlines()[1:] if l.strip() and "\tdevice" in l]
        adb_status["connected_devices"] = lines
    except Exception as exc:
        adb_status["note"] = str(exc)

    out = {"all_protected_files_intact": all_ok, "checked_count": len(results), "files": results, "android_adb": adb_status}
    (DATA_DIR / "post_realism_integrity_check.json").write_text(json.dumps(out, indent=2), encoding="utf-8")
    print(f"\n=== PROTECTED BASELINE INTEGRITY: {sum(1 for x in results if x['match'])}/{len(results)} BYTE-FOR-BYTE INTACT ===")
    print(f"=== PHYSICAL ANDROID ADB CHECK: {adb_status} ===")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", choices=["ab", "views", "regression", "fingerprints", "all"], default="all")
    ap.add_argument("--eval-only", action="store_true")
    args = ap.parse_args()

    if args.suite in ("ab", "all"):
        run_ab_and_gpucull_benchmarks(eval_only=args.eval_only)
    if args.suite in ("views", "all"):
        run_8cameras_and_6weathers(eval_only=args.eval_only)
    if args.suite in ("regression", "all"):
        run_15scenario_regression(eval_only=args.eval_only)
    if args.suite in ("fingerprints", "all"):
        verify_protected_fingerprints_and_adb()


if __name__ == "__main__":
    main()

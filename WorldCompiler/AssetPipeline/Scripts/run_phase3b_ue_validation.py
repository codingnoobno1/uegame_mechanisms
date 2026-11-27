"""Milestones 18, 19 & 20 — Lock-Aware UE 5.3.2 MaterialLab, Two-Tile Streaming Pilot & Benchmarks A-F Runner.

STRICT CROSS-AGENT LOCK PROTOCOL:
  - Inspects `D:/uegame/UNREAL_EXCLUSIVE.lock` via `SharedUnrealLock`.
  - Refuses to launch Unreal if Claude (`claude-ows`) or any UnrealEditor process holds the lock!
  - Acquires lock atomically, runs selected UE suites (`materiallab`, `twotile`, `benchmarks`, `all`),
    writes `design/TricityPhase3B/runtime_benchmark_results.json`, and ALWAYS releases lock in `finally:`.
"""
import argparse
import json
import math
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

WC_DIR = Path(r"D:\uegame\amityhorror\WorldCompiler")
sys.path.insert(0, str(WC_DIR))
from tricity.incremental_compiler import SharedUnrealLock

PROJECT = r"D:\uegame\amityhorror\amityhorror.uproject"
EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
P3B_DIR = WC_DIR / "design" / "TricityPhase3B"
CAP_ROOT = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\TricityPhase3B")
M = 100.0


def _run_editor_script(py_script: Path, label: str, lock: SharedUnrealLock, timeout_s: int = 900):
    py_fwd = str(py_script.resolve()).replace("\\", "/")
    cmd = [
        EDITOR, PROJECT, "-unattended", "-nop4", "-nosplash", "-noxgeshadercompile",
        f"-ExecCmds=py {py_fwd}",
    ]
    print(f"[{label}] Launching UnrealEditor Python script: {py_fwd}")
    proc = subprocess.Popen(cmd)
    lock.heartbeat(unreal_pid=proc.pid, progress_note=f"running:{label}")
    rc = proc.wait(timeout=timeout_s)
    lock.heartbeat(unreal_pid=0, progress_note=f"finished:{label}:rc={rc}")
    if rc != 0:
        raise RuntimeError(f"[{label}] UnrealEditor exited with rc={rc}")
    return rc


def _run_game_spec(map_url: str, spec_path: Path, label: str, lock: SharedUnrealLock, timeout_s: int = 720):
    cmd = [
        EDITOR, PROJECT, map_url, "-game", "-windowed", "-ResX=1920", "-ResY=1080",
        "-unattended", "-nop4", "-nosplash", "-noxgeshadercompile",
        "-NoAmityStartMenu", "-TricityEnvDirector",
        f"-TricityDriveTest={spec_path}",
    ]
    print(f"[{label}] Launching 1920x1080 standalone -game on {map_url}...")
    proc = subprocess.Popen(cmd)
    lock.heartbeat(unreal_pid=proc.pid, progress_note=f"game:{label}")
    rc = proc.wait(timeout=timeout_s)
    lock.heartbeat(unreal_pid=0, progress_note=f"finished_game:{label}:rc={rc}")
    out_dir = Path(json.loads(spec_path.read_text(encoding="utf-8"))["out_dir"])
    raw = out_dir / "raw_results.json"
    if not raw.exists():
        raise RuntimeError(f"[{label}] Missing raw telemetry output: {raw} (rc={rc})")
    return json.loads(raw.read_text(encoding="utf-8"))


def run_material_lab(lock: SharedUnrealLock):
    _run_editor_script(WC_DIR / "AssetPipeline" / "Scripts" / "build_ue_materials_and_lab.py", "Build_MaterialLab", lock)
    out_dir = CAP_ROOT / "MaterialLab_5Light_MultiDist"
    out_dir.mkdir(parents=True, exist_ok=True)
    views = [
        # 5 Milestone 18 Lighting Conditions across the 20-material bay
        {"name": "ML01_ClearDaylight_Overview", "loc": [1400.0, 950.0, 420.0], "look_at": [1400.0, 0.0, 130.0], "fov": 68.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "ML02_GoldenHour_Overview",    "loc": [1400.0, 950.0, 420.0], "look_at": [1400.0, 0.0, 130.0], "fov": 68.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "GoldenHourEvening", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "ML03_Overcast_Overview",      "loc": [1400.0, 950.0, 420.0], "look_at": [1400.0, 0.0, 130.0], "fov": 68.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "OvercastMonsoon", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "ML04_MonsoonWet_Overview",    "loc": [1400.0, 950.0, 420.0], "look_at": [1400.0, 0.0, 130.0], "fov": 68.0, "settle_s": 3.5, "measure_s": 1.5, "weather_preset": "ActiveMonsoonRain", "env_profile": "WindowsMedium", "fps_cap": 0, "console_cmds": ["tricity.wetness 0.90 0.75"]},
        {"name": "ML05_Night_Overview",         "loc": [1400.0, 950.0, 420.0], "look_at": [1400.0, 0.0, 130.0], "fov": 68.0, "settle_s": 3.0, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0, "console_cmds": ["tricity.time 21.5"]},
        # 5 Distances (0.5m, 2m, 5m, 15m, 50m) on A/B Comparison Bay (Asphalt, Plaster, Brick, Kerb, Cobble, Shutter!)
        {"name": "ML06_AB_Dist_0_5m", "loc": [420.0, 1610.0, 145.0], "look_at": [420.0, 1550.0, 145.0], "fov": 64.0, "settle_s": 2.5, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "ML07_AB_Dist_2m",   "loc": [420.0, 1750.0, 150.0], "look_at": [420.0, 1550.0, 145.0], "fov": 64.0, "settle_s": 2.5, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "ML08_AB_Dist_5m",   "loc": [900.0, 2050.0, 200.0], "look_at": [900.0, 1550.0, 145.0], "fov": 66.0, "settle_s": 2.5, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "ML09_AB_Dist_15m",  "loc": [1050.0, 3050.0, 320.0],"look_at": [1050.0, 1550.0, 145.0], "fov": 66.0, "settle_s": 2.5, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
        {"name": "ML10_AB_Dist_50m",  "loc": [1050.0, 6550.0, 750.0],"look_at": [1050.0, 1550.0, 145.0], "fov": 66.0, "settle_s": 2.5, "measure_s": 1.5, "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0},
    ]
    spec = out_dir / "spec.json"
    spec.write_text(json.dumps({"label": "TricityPhase3B_MaterialLab", "out_dir": str(out_dir), "warmup_s": 5.0, "probe_only": True, "views": views}, indent=2), encoding="utf-8")
    return _run_game_spec("/Game/Tricity_UT/Simulation/Tricity_MaterialLab", spec, "Capture_MaterialLab", lock)


def run_two_tile_and_benchmarks(lock: SharedUnrealLock):
    _run_editor_script(WC_DIR / "tricity" / "build_two_tile_pilot_ue.py", "Build_TwoTilePilot82A", lock)
    rep = json.loads((P3B_DIR / "ue_two_tile_pilot_build_report.json").read_text(encoding="utf-8"))
    pts = rep["seam_crossing_points_m"]
    fwd_path = [[round(p[0] * M, 1), round(-p[1] * M, 1), 45.0] for p in pts[1:]]
    rev_pts = list(reversed(pts))
    rev_path = [[round(p[0] * M, 1), round(-p[1] * M, 1), 45.0] for p in rev_pts[1:]]

    def _yaw(a, b):
        return round(-math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 2)

    s_fwd = [round(pts[0][0] * M, 1), round(-pts[0][1] * M, 1), round((pts[0][2] + 0.55) * M, 1)]
    s_rev = [round(rev_pts[0][0] * M, 1), round(-rev_pts[0][1] * M, 1), round((rev_pts[0][2] + 0.55) * M, 1)]

    def _sc(name, start, yaw, path, fps_cap=0, hide_tags=None, env_profile="WindowsMedium", take_shot=True):
        return {
            "name": name, "start": start, "yaw": yaw, "settle_s": 2.5, "duration_s": 14.0, "stop_s": 1.5,
            "path": path, "weather_preset": "ClearSummerDay", "env_profile": env_profile, "traction_mode": "Dry",
            "fps_cap": fps_cap, "hide_hud": True, "disable_screen_messages": True,
            "shots": [{"t": 7.0, "name": name}] if take_shot else [],
            "hide_actor_tags": hide_tags or [],
        }

    out_dir = CAP_ROOT / "TwoTilePilot_Seam_And_BenchAF"
    out_dir.mkdir(parents=True, exist_ok=True)
    scenarios = [
        # Bidirectional seam crossing across X=0 (MT_m001_m001 <-> MT_p000_m001)
        _sc("TwoTile_Seam_Forward_60cap", s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=60),
        _sc("TwoTile_Seam_Reverse_60cap", s_rev, _yaw(rev_pts[0], rev_pts[min(2, len(rev_pts) - 1)]), rev_path, fps_cap=60),
        # Benchmark matrix configurations A-F (Uncapped + 60-cap + AndroidLow desktop sim)
        _sc("Bench_A_TerrainOnly_Uncapped",      s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=0, hide_tags=["Phase3BRoad", "Phase3BBld", "Phase3BVeg"], take_shot=False),
        _sc("Bench_B_TerrainRoads_Uncapped",     s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=0, hide_tags=["Phase3BBld", "Phase3BVeg"], take_shot=False),
        _sc("Bench_C_TerrainRoadsVeg_Uncapped",  s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=0, hide_tags=["Phase3BBld"], take_shot=False),
        _sc("Bench_D_TerrainRoadsBld_Uncapped",  s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=0, hide_tags=["Phase3BVeg"], take_shot=False),
        _sc("Bench_E_Complete_Uncapped",         s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=0, hide_tags=[], take_shot=True),
        _sc("Bench_E_Complete_60cap",            s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=60, hide_tags=[], take_shot=False),
        _sc("Bench_F_AndroidLow_DesktopSim",     s_fwd, _yaw(pts[0], pts[min(2, len(pts) - 1)]), fwd_path, fps_cap=0, hide_tags=[], env_profile="AndroidLow", take_shot=True),
    ]
    spec = out_dir / "spec.json"
    spec.write_text(json.dumps({"label": "TricityPhase3B_TwoTilePilot", "out_dir": str(out_dir), "warmup_s": 6.0, "block_physical_input": True, "scenarios": scenarios}, indent=2), encoding="utf-8")
    return _run_game_spec("/Game/Tricity_UT/Simulation/Tricity_TwoTilePilot_82A", spec, "Run_TwoTilePilot_And_BenchAF", lock)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", choices=["materiallab", "twotile", "all"], default="all")
    args = ap.parse_args()

    lock = SharedUnrealLock(owner="antigravity-phase3b")
    st = lock.inspect()
    if st["locked"] and not st["stale"]:
        print("REFUSED_LOCK_BUSY:", json.dumps(st, indent=2))
        sys.exit(2)
    if not lock.acquire(purpose=f"phase3b_{args.suite}", milestone="M18-M20"):
        print("REFUSED_ATOMIC_ACQUIRE_FAILED")
        sys.exit(2)

    results = {"schema": "tricity-phase3b-runtime-benchmarks-v1", "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")}
    try:
        if args.suite in ("materiallab", "all"):
            results["material_lab"] = run_material_lab(lock)
        if args.suite in ("twotile", "all"):
            results["two_tile_and_benchmarks"] = run_two_tile_and_benchmarks(lock)
    finally:
        lock.release()

    (P3B_DIR / "runtime_benchmark_results.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    print("Saved runtime_benchmark_results.json and released UNREAL_EXCLUSIVE.lock cleanly.")


if __name__ == "__main__":
    main()

r"""Run packaged standalone G1 executable validation suites (Edge Cases + 10-Cycle Stress, and Clean 6-Stage Benchmark).

Assumes caller (e.g. D:/uegame/UnrealJobQueue/worker.py) already holds D:/uegame/UNREAL_EXCLUSIVE.lock.
Does NOT modify TricityPortal or TricityBuildingInterior or production maps.
"""
import argparse
import os
import subprocess
import sys
import time

MAP_PATH = "/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP"
SPECS_GEN = r"D:\uegame\amityhorror\WorldCompiler\ows_arch\g1_hardened_specs.py"
ANALYZER = r"D:\uegame\amityhorror\WorldCompiler\ows_arch\g1_analyze_results.py"


def run_suite(exe_path, spec_path, log_path, res_x=1920, res_y=1080, timeout_s=300):
    os.makedirs(os.path.dirname(log_path), exist_ok=True)
    cmd = [
        exe_path,
        "-windowed",
        "-WinX=40",
        "-WinY=40",
        f"-ResX={res_x}",
        f"-ResY={res_y}",
        "-nosplash",
        "-NoAmityStartMenu",
        "-TricityStartOnFoot",
        f"-TricityStartMap={MAP_PATH}",
        f"-TricityDriveTest={spec_path.replace(os.sep, '/')}",
        "-nosound",
        "-log",
        f"-abslog={log_path}",
    ]
    print(f"[G1-PKG] Launching: {' '.join(cmd)}", flush=True)
    t0 = time.time()
    p = subprocess.Popen(cmd)
    try:
        rc = p.wait(timeout=timeout_s)
    except subprocess.TimeoutExpired:
        print(f"[G1-PKG] Timeout ({timeout_s}s); terminating pid={p.pid}", flush=True)
        p.terminate()
        try:
            p.wait(timeout=10)
        except Exception:
            p.kill()
        rc = 124
    print(f"[G1-PKG] Finished {os.path.basename(spec_path)} rc={rc} in {time.time() - t0:.1f}s", flush=True)
    return rc


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--exe",
        default=r"D:\uegame\amityhorror_build\V4_G1_Hardened\Packaged_Win64\Windows\amityhorror\Binaries\Win64\amityhorror.exe",
    )
    ap.add_argument(
        "--out-dir",
        default=r"D:\uegame\amityhorror_build\V4_G1_Hardened\packaged_run",
    )
    args = ap.parse_args()

    if not os.path.exists(args.exe):
        print(f"[G1-PKG] ERROR: Packaged executable not found: {args.exe}", flush=True)
        sys.exit(2)

    os.makedirs(args.out_dir, exist_ok=True)
    # 1) Generate clean specs targeting packaged out-dir
    subprocess.run([sys.executable, SPECS_GEN, args.out_dir], check=True)

    # 2) Run packaged edge cases + 10-cycle stress + vehicle rejection + blocked/missing + disconnect cleanup
    rc1 = run_suite(
        args.exe,
        os.path.join(args.out_dir, "spec_edge_cases.json"),
        os.path.join(args.out_dir, "game_g1_edge_cases.log"),
        res_x=1920,
        res_y=1080,
        timeout_s=260,
    )
    ec_raw = os.path.join(args.out_dir, "edge_cases", "raw_results.json")
    if not os.path.exists(ec_raw):
        print(f"[G1-PKG] ERROR: Missing {ec_raw} (rc={rc1})", flush=True)
        sys.exit(3)

    # 3) Run packaged 6-stage benchmark (all 6 stages with r.ProfileGPU.ShowUI 0)
    rc2 = run_suite(
        args.exe,
        os.path.join(args.out_dir, "spec_benchmark_6stage.json"),
        os.path.join(args.out_dir, "game_g1_benchmark_6stage.log"),
        res_x=1920,
        res_y=1080,
        timeout_s=360,
    )
    bm_raw = os.path.join(args.out_dir, "benchmark_6stage", "raw_results.json")
    if not os.path.exists(bm_raw):
        print(f"[G1-PKG] ERROR: Missing {bm_raw} (rc={rc2})", flush=True)
        sys.exit(4)

    # 4) Analyze packaged results
    subprocess.run([sys.executable, ANALYZER, args.out_dir], check=True)
    print(f"[G1-PKG] All packaged validation suites completed -> {args.out_dir}", flush=True)


if __name__ == "__main__":
    main()

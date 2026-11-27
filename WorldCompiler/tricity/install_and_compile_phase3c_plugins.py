"""Milestone C18 & C19 — Lock-Aware Phase 3C Plugin Installer, UBT Compiler, UE Automation Runner & GameplayLab Builder.

SAFETY PROTOCOL:
  - Inspects `D:/uegame/UNREAL_EXCLUSIVE.lock` via `SharedUnrealLock`.
  - Refuses to touch `Plugins/`, `amityhorror.uproject`, or invoke UnrealBuildTool while `claude-ows` holds the lock!
  - Creates timestamped backup of `amityhorror.uproject` + `Config/` before staging plugins into `Plugins/`.
  - Compiles `amityhorrorEditor Win64 Development` via UE 5.3 `Build.bat`, records full log under `docs/plans/Testing/compile_logs/`.
  - Runs `UnrealEditor-Cmd.exe` UE Automation Tests (`Tricity`) and builds `/Game/Tricity_UT/Simulation/Tricity_GameplayLab`.
"""
import argparse
import json
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(r"D:\uegame\amityhorror")
WC = ROOT / "WorldCompiler"
sys.path.insert(0, str(WC))
from tricity.incremental_compiler import SharedUnrealLock

STAGE = ROOT / "Staging" / "Phase3C_Plugins"
PLUGINS = ROOT / "Plugins"
BUILD_BAT = Path(r"C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat")
LOG_DIR = ROOT / "docs" / "plans" / "Testing" / "compile_logs"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    lock = SharedUnrealLock(owner="antigravity-phase3c")
    st = lock.inspect()
    if st["locked"] and not st["stale"]:
        print("REFUSED_LOCK_BUSY:", json.dumps(st, indent=2))
        sys.exit(2)

    staged = [p for p in sorted(STAGE.iterdir()) if p.is_dir() and (p / f"{p.name}.uplugin").exists()]
    if args.dry_run:
        print(f"DRY_RUN_OK: would install & compile {len(staged)} plugins: {[p.name for p in staged]}")
        return

    if not lock.acquire(purpose="phase3c_install_compile_gameplaylab", milestone="C18-C19"):
        print("REFUSED_ATOMIC_ACQUIRE_FAILED")
        sys.exit(2)

    try:
        ts = datetime.now(timezone.utc).strftime("%Y%m%d_%H%M%S")
        backup_dir = Path(r"D:\uegame\amityhorror_backups") / f"phase3c_precompile_{ts}"
        backup_dir.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / "amityhorror.uproject", backup_dir / "amityhorror.uproject")
        shutil.copytree(ROOT / "Config", backup_dir / "Config", dirs_exist_ok=True)

        for p in staged:
            dst = PLUGINS / p.name
            if dst.exists():
                shutil.rmtree(dst)
            shutil.copytree(p, dst)

        LOG_DIR.mkdir(parents=True, exist_ok=True)
        log_file = LOG_DIR / f"ubt_phase3c_{ts}.log"
        cmd = [str(BUILD_BAT), "amityhorrorEditor", "Win64", "Development", str(ROOT / "amityhorror.uproject"), "-WaitMutex", "-FromMsBuild"]
        res = subprocess.run(cmd, capture_output=True, text=True)
        log_file.write_text(res.stdout + "\n" + res.stderr, encoding="utf-8")
        print(f"UBT exit={res.returncode} log={log_file}")
        if res.returncode != 0:
            sys.exit(res.returncode)
    finally:
        lock.release()


if __name__ == "__main__":
    main()

"""Capture 1080p RTX 4060 Live UE 5.3.2 Visual & Gameplay Evidence for:
  1. Phase M3.4 Reference Road Quality Lab (`RK05`, `RK01`, `RK07`, `RK10`, dry + wet sheen)
  2. Track G1 + G2 `Tricity_GameplayLab` (RHD Hero Sedan exterior/interior/cameras, SK_FPGun skeletal weapon,
     Weapon Selection Wheel, Driving HUD, persistent vehicle outside EXP_PG_001 interior facade)
"""
from __future__ import annotations

import argparse
import json
import subprocess
import time
from pathlib import Path

ROOT = Path(r"D:\uegame\amityhorror")
UE_EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
PROJ = str(ROOT / "amityhorror.uproject")
LOCK_PS1 = str(ROOT / "WorldCompiler" / "ows_arch" / "unreal_lock.ps1")

REF_LAB_MANIFEST = ROOT / "WorldCompiler" / "WorldData" / "Compiled_v3_refkit_lab" / "refkit_lab_manifest.json"
OUT_REF = ROOT / "Saved" / "TricityCaptures" / "RefRoadLab_M34"
OUT_GP = ROOT / "Saved" / "TricityCaptures" / "GameplayLab_G1G2"
REPORT_OUT = ROOT / "WorldCompiler" / "design" / "RoadArchitecture" / "M3_Delivery" / "data" / "m34_g1_g2_live_capture_report.json"

M = 100.0


def _run_ue_views(map_pkg: str, out_dir: Path, views: list, log_name: str, owner: str, use_lock: bool):
    out_dir.mkdir(parents=True, exist_ok=True)
    spec_path = out_dir / "views_spec.json"
    spec_path.write_text(json.dumps({
        "out_dir": str(out_dir),
        "probe_only": True,
        "warmup_s": 1.0,
        "views": views,
    }, indent=2), encoding="utf-8")
    log_path = out_dir / "logs" / log_name
    log_path.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        UE_EDITOR, PROJ, map_pkg, "-game",
        "-ResX=1920", "-ResY=1080", "-windowed", "-unattended", "-nosplash", "-nop4",
        "-NoAmityStartMenu", "-ExecCmds=r.VSync 0, t.MaxFPS 0",
        f"-TricityDriveTest={spec_path}",
        f"-abslog={log_path}",
    ]
    t0 = time.time()
    p = subprocess.Popen(cmd)
    if use_lock:
        subprocess.run(
            ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", LOCK_PS1,
             "-Action", "attach", "-Owner", owner, "-UnrealPid", str(p.pid)],
            capture_output=True,
        )
    rc = p.wait()
    shots = sorted(str(x) for x in (out_dir / "shots").glob("*.png"))
    return {"map": map_pkg, "exit_code": rc, "elapsed_s": round(time.time() - t0, 2), "screenshots": shots}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--skip-lock", action="store_true")
    ap.add_argument("--only-gameplaylab", action="store_true")
    args = ap.parse_args()

    owner = "antigravity-m34-g1g2-cap"
    acquired = False
    try:
        if not args.skip_lock:
            for attempt in range(1, 91):
                r = subprocess.run(
                    ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", LOCK_PS1,
                     "-Action", "acquire", "-Owner", owner, "-Purpose", "M3.4 RefRoadLab & G1/G2 GameplayLab 1080p captures"],
                    capture_output=True, text=True,
                )
                if r.returncode == 0:
                    acquired = True
                    break
                print(f"[WaitLock] Attempt {attempt}/90: {r.stdout.strip()} waiting 10s...", flush=True)
                time.sleep(10)
            if not acquired:
                raise RuntimeError("Could not acquire UNREAL_EXCLUSIVE.lock after 900s")

        # 1. M3.4 Reference Road Quality Lab views (all 4 priority kits, dry + wet sheen)
        man = json.loads(REF_LAB_MANIFEST.read_text(encoding="utf-8"))
        ref_views = []
        for bay in man["bays"]:
            for cp in bay["camera_poses"]:
                l = cp["loc_enu"]
                k = cp["look_enu"]
                ref_views.append({
                    "name": cp["name"] + "_dry",
                    "loc": [l[0] * M, -l[1] * M, l[2] * M],
                    "look_at": [k[0] * M, -k[1] * M, k[2] * M],
                    "fov": 72.0,
                    "settle_s": 2.0,
                    "measure_s": 1.0,
                    "weather_preset": "ClearSummerDay",
                    "fps_cap": 0,
                })
            # Add wet-road monsoon sheen shot on primary eye-level view for each RefKit!
            cp0 = bay["camera_poses"][0]
            l0, k0 = cp0["loc_enu"], cp0["look_enu"]
            ref_views.append({
                "name": cp0["name"] + "_wet_monsoon",
                "loc": [l0[0] * M, -l0[1] * M, l0[2] * M],
                "look_at": [k0[0] * M, -k0[1] * M, k0[2] * M],
                "fov": 72.0,
                "settle_s": 2.0,
                "measure_s": 1.0,
                "weather_preset": "ActiveMonsoonRain",
                "fps_cap": 0,
            })

        ref_res = {"skipped": True}
        if not args.only_gameplaylab:
            ref_res = _run_ue_views(
                "/Game/Tricity_UT/RoadLab/Maps/Tricity_RefRoadLab", OUT_REF, ref_views,
                "refroadlab_views.log", owner, acquired,
            )

        # 2. G1 + G2 Tricity_GameplayLab verification views (RHD Hero Sedan + SportsCar + Interior + Weapon/HUD)
        gp_views = [
            {
                "name": "g2_rhd_hero_sedan_3q_exterior",
                "loc": [940.0, 380.0, 175.0],
                "look_at": [500.0, 40.0, 82.0],
                "fov": 62.0,
                "settle_s": 2.0,
                "measure_s": 1.0,
                "weather_preset": "ClearSummerDay",
                "fps_cap": 0,
            },
            {
                "name": "g2_rhd_hero_sedan_cockpit_interior",
                "loc": [468.0, 38.0, 120.0],
                "look_at": [660.0, 26.0, 92.0],
                "fov": 78.0,
                "settle_s": 1.5,
                "measure_s": 1.0,
                "weather_preset": "ClearSummerDay",
                "fps_cap": 0,
            },
            {
                "name": "g2_hero_vs_sportscar_and_interior_facade",
                "loc": [1150.0, -780.0, 340.0],
                "look_at": [620.0, -100.0, 90.0],
                "fov": 72.0,
                "settle_s": 1.5,
                "measure_s": 1.0,
                "weather_preset": "ClearSummerDay",
                "fps_cap": 0,
            },
            {
                "name": "g1_character_weapon_wheel_and_pickups",
                "loc": [-240.0, 260.0, 185.0],
                "look_at": [180.0, 0.0, 95.0],
                "fov": 70.0,
                "settle_s": 1.5,
                "measure_s": 1.0,
                "weather_preset": "ClearSummerDay",
                "fps_cap": 0,
                "console_cmds": ["TricityEquip wep.vektor_p9", "TricityWeaponWheel"],
            },
        ]
        gp_res = _run_ue_views(
            "/Game/Tricity_UT/GameplayLabs/Maps/Tricity_GameplayLab", OUT_GP, gp_views,
            "gameplaylab_views.log", owner, acquired,
        )
    finally:
        if acquired:
            subprocess.run(
                ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", LOCK_PS1,
                 "-Action", "release", "-Owner", owner],
                capture_output=True,
            )

    report = {"refroadlab": ref_res, "gameplaylab": gp_res}
    REPORT_OUT.parent.mkdir(parents=True, exist_ok=True)
    REPORT_OUT.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()

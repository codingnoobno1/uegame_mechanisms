"""Automated Chaos Vehicle Traversal & Weather Verification Suite for Tricity_SukhnaLake.

Runs inside a real GPU game session:
  UnrealEditor.exe D:/uegame/amityhorror/amityhorror.uproject \
      /Game/Tricity_UT/Simulation/Tricity_SukhnaLake -game \
      -TricityDriveTest=<spec.json> -NoAmityStartMenu -ResX=1280 -ResY=720 -Windowed

Tests:
  1. SK1_sarovar_path_sunny        : Chaos drive along Sarovar Path overlooking Sukhna Lake (ClearSummerDay)
  2. SK2_lakefront_monsoon_rain    : 3D road drive under ActiveMonsoonRain (live MPC water ripples + wet landscape)
  3. SK3_golden_hour_lake_approach : GoldenHourEvening drive near Sukhna complex & promenade
"""
import json
import math
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402

PROJECT = r"D:\uegame\amityhorror\amityhorror.uproject"
EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
MAP_URL = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake"
COMPILED = HERE / "WorldData" / "Compiled" / "chandigarh_sukhna"
OUT_DIR = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\SukhnaLakeDrive")
M = 100.0


def _resample_3d(pts, step=3.0, max_len_m=120.0):
    if len(pts) < 2:
        return pts
    out = [pts[0]]
    acc = 0.0
    for a, b in zip(pts, pts[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        if L < 1e-3:
            continue
        k = max(1, int(math.ceil(L / step)))
        for s in range(1, k + 1):
            t = s / k
            p = [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]
            acc += L / k
            out.append(p)
            if acc >= max_len_m:
                return out
    return out


def _make_path_scenario(name, pts_xyz, kph, weather, traction="Dry", shots=(), settle_s=3.0, stop_s=2.5):
    pts = _resample_3d(pts_xyz, step=3.0, max_len_m=110.0)
    a, b = pts[0], pts[min(2, len(pts) - 1)]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    L = sum(math.hypot(q[0] - p[0], q[1] - p[1]) for p, q in zip(pts, pts[1:]))
    dur = round(max(14.0, L / (max(14.0, kph) / 3.6) * 2.2 + 8.0), 1)
    return {
        "name": name,
        "start": [round(a[0] * M, 1), round(-a[1] * M, 1), round((a[2] + 0.85) * M, 1)],
        "yaw": round(-yaw_enu, 2),
        "settle_s": settle_s,
        "stop_s": stop_s,
        "duration_s": dur,
        "path": [[round(p[0] * M, 1), round(-p[1] * M, 1), float(kph)] for p in pts],
        "weather_preset": weather,
        "env_profile": "WindowsMedium",
        "traction_mode": traction,
        "fps_cap": 60,
        "hide_hud": True,
        "disable_screen_messages": True,
        "shots": [{"t": t, "name": n} for t, n in shots],
    }


def build_spec():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    report = json.loads((COMPILED / "ue_sukhna_build_report.json").read_text(encoding="utf-8"))
    lanes = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]

    pts_main = report["drive_path_points"]
    sc1 = _make_path_scenario(
        "SK1_sarovar_path_sunny",
        pts_main,
        kph=34.0,
        weather="ClearSummerDay",
        traction="Dry",
        shots=[(2.0, "sukhna_sarovar_sunny_1"), (6.0, "sukhna_sarovar_sunny_2")],
    )

    # Pick a second lakefront road lane (or reversed Sarovar Path) for Monsoon Rain test
    alt_pts = None
    best_len = 0.0
    for l in lanes:
        if l["id"] == report["start_lane"]:
            continue
        ipts = [p for p in l["points"] if 6200.0 <= p[0] <= 7600.0 and 10400.0 <= p[1] <= 11800.0]
        if len(ipts) >= 5:
            L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(ipts, ipts[1:]))
            if L > best_len:
                best_len = L
                alt_pts = ipts
    if not alt_pts:
        alt_pts = list(reversed(pts_main))

    sc2 = _make_path_scenario(
        "SK2_lakefront_monsoon_rain",
        alt_pts,
        kph=30.0,
        weather="ActiveMonsoonRain",
        traction="Wet",
        shots=[(3.0, "sukhna_monsoon_rain")],
    )

    sc3 = _make_path_scenario(
        "SK3_golden_hour_lake_approach",
        pts_main,
        kph=32.0,
        weather="GoldenHourEvening",
        traction="Dry",
        shots=[(3.5, "sukhna_golden_hour")],
    )

    spec = {
        "out_dir": str(OUT_DIR),
        "warmup_s": 8.0,
        "block_physical_input": True,
        "scenarios": [sc1, sc2, sc3],
    }
    spec_path = OUT_DIR / "sukhna_drive_spec.json"
    spec_path.write_text(json.dumps(spec, indent=2), encoding="utf-8")
    return spec_path


def evaluate_telemetry(tel_path):
    tel = json.loads(tel_path.read_text(encoding="utf-8"))
    results = []
    all_pass = True
    for sc in tel.get("scenarios", []):
        samples = sc.get("samples", [])
        if not samples:
            results.append({"name": sc["name"], "pass": False, "reason": "no telemetry samples"})
            all_pass = False
            continue
        p0, p1 = samples[0]["loc"], samples[-1]["loc"]
        dist_m = math.hypot(p1[0] - p0[0], p1[1] - p0[1]) / M
        max_kph = max(abs(s.get("kph", 0.0)) for s in samples)
        max_pitch = max(abs(s.get("rot", [0, 0, 0])[1]) for s in samples)
        max_roll = max(abs(s.get("rot", [0, 0, 0])[2]) for s in samples)
        min_z_m = min(s["loc"][2] / M for s in samples)
        max_z_m = max(s["loc"][2] / M for s in samples)
        fs = sc.get("frame_stats", {})
        dcs = [s["draw_calls"] for s in samples if "draw_calls" in s]
        tris = [s["triangles"] for s in samples if "triangles" in s]
        surfaces = sorted({s.get("surface_actor", "") for s in samples if s.get("surface_actor")})
        checks = {
            "path_completed": bool(sc.get("path_completed", False)),
            "moved_forward_15m": dist_m >= 15.0,
            "reached_15kph": max_kph >= 15.0,
            "upright_roll_lt_35deg": max_roll < 35.0,
            "upright_pitch_lt_35deg": max_pitch < 35.0,
            "never_fell_through_world": min_z_m > 30.0,
        }
        ok = all(checks.values())
        if not ok:
            all_pass = False
        results.append({
            "name": sc["name"],
            "pass": ok,
            "weather_preset": sc.get("weather_preset"),
            "traction_mode": sc.get("traction_mode"),
            "path_completed": bool(sc.get("path_completed", False)),
            "dist_m": round(dist_m, 2),
            "max_kph": round(max_kph, 1),
            "z_range_m": [round(min_z_m, 2), round(max_z_m, 2)],
            "max_abs_roll_deg": round(max_roll, 1),
            "max_abs_pitch_deg": round(max_pitch, 1),
            "surfaces_driven": surfaces[:6],
            "frame_stats": fs,
            "draw_calls_avg": round(sum(dcs) / len(dcs), 1) if dcs else None,
            "triangles_avg": int(sum(tris) / len(tris)) if tris else None,
            "checks": checks,
        })
    summary = {"all_pass": all_pass, "scenarios": results}
    (OUT_DIR / "sukhna_drive_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary, indent=2))
    return summary


def main():
    if "--eval-only" in sys.argv:
        summary = evaluate_telemetry(OUT_DIR / "raw_results.json")
        if not summary["all_pass"]:
            sys.exit(2)
        return
    spec_path = build_spec()
    log_path = OUT_DIR / "drive_test.log"
    cmd = [
        EDITOR, PROJECT, MAP_URL, "-game",
        f"-TricityDriveTest={spec_path}",
        "-NoAmityStartMenu", "-unattended", "-nosplash", "-noxgeshadercompile", "-nop4",
        "-ResX=1280", "-ResY=720", "-Windowed",
        f"-abslog={log_path}",
    ]
    print("Launching:", " ".join(cmd))
    res = subprocess.run(cmd, timeout=360)
    print("UnrealEditor exit code:", res.returncode)
    tel_path = OUT_DIR / "raw_results.json"
    if not tel_path.exists():
        raise RuntimeError(f"Missing telemetry output: {tel_path}")
    summary = evaluate_telemetry(tel_path)
    if not summary["all_pass"]:
        sys.exit(2)


if __name__ == "__main__":
    main()

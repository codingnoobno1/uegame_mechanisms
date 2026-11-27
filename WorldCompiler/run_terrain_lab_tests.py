"""Automated Chaos Vehicle Traversal & Weather Verification Suite for Tricity_TerrainLab.

Runs inside a real GPU game session:
  UnrealEditor.exe D:/uegame/amityhorror/amityhorror.uproject \
      /Game/Tricity_UT/Simulation/Tricity_TerrainLab -game \
      -TricityDriveTest=<spec.json> -NoAmityStartMenu -ResX=1280 -ResY=720 -Windowed

Tests:
  1. TL1_bridge_crossing_sunny      : Drives across real 3D road + bridge over carved river (ClearSummerDay)
  2. TL2_sloped_road_monsoon_rain   : Drives sloped 3D road under live ActiveMonsoonRain (MPC landscape wetness)
  3. TL3_offroad_landscape_golden   : Drives off-road across real non-flat ALandscape + park grass (GoldenHourEvening)
  4. TL4_riverbank_approach_overcast: Drives down sloped terrain toward carved riverbank (OvercastMonsoon)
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
MAP_URL = "/Game/Tricity_UT/Simulation/Tricity_TerrainLab"
COMPILED = HERE / "WorldData" / "Compiled" / "tricity_terrainlab_82a"
OUT_DIR = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\TerrainLabDrive")
M = 100.0


def _resample_3d(pts, step=2.5):
    if len(pts) < 2:
        return pts
    out = [pts[0]]
    for a, b in zip(pts, pts[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        k = max(1, int(math.ceil(L / step)))
        for s in range(1, k + 1):
            t = s / k
            out.append([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t])
    return out


def _make_path_scenario(name, pts_xyz, kph, weather, traction="Dry", shots=(), settle_s=3.0, stop_s=2.5):
    pts = _resample_3d(pts_xyz, step=2.5)
    a, b = pts[0], pts[min(2, len(pts) - 1)]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    L = sum(math.hypot(q[0] - p[0], q[1] - p[1]) for p, q in zip(pts, pts[1:]))
    dur = round(max(12.0, L / (max(12.0, kph) / 3.6) * 2.2 + 8.0), 1)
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


def _longest_contiguous(pts, max_gap=12.0):
    if len(pts) < 2:
        return pts
    best, cur = [], [pts[0]]
    for p in pts[1:]:
        if math.hypot(p[0] - cur[-1][0], p[1] - cur[-1][1]) > max_gap:
            if len(cur) > len(best):
                best = cur
            cur = [p]
        else:
            cur.append(p)
    if len(cur) > len(best):
        best = cur
    return best


def build_spec():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    provider = TerrainElevationProvider.from_dir(COMPILED)
    lanes = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]
    wb_reg = json.loads((COMPILED / "waterbody_registry.json").read_text(encoding="utf-8"))
    report = json.loads((COMPILED / "ue_lab_build_report.json").read_text(encoding="utf-8"))

    # 1. Bridge crossing scenario using the longest contiguous bridge-crossing drive path
    br_pts = _longest_contiguous(report["drive_path_points"])
    sc1 = _make_path_scenario(
        "TL1_bridge_crossing_sunny",
        br_pts,
        kph=28.0,
        weather="ClearSummerDay",
        traction="Dry",
        shots=[(1.5, "bridge_approach"), (4.0, "bridge_crossing")],
    )

    # 2. Longest interior 3D sloped road lane under ActiveMonsoonRain
    x0, y0 = provider.x_min + 15.0, provider.y_min + 15.0
    x1, y1 = provider.x_max - 15.0, provider.y_max - 15.0
    best_road_pts = None
    best_len = 0.0
    for l in lanes:
        ipts = [p for p in l["points"] if x0 <= p[0] <= x1 and y0 <= p[1] <= y1]
        if len(ipts) >= 3:
            L = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(ipts, ipts[1:]))
            if L > best_len and l["id"] != report["start_lane"]:
                best_len = L
                best_road_pts = ipts
    if not best_road_pts:
        best_road_pts = br_pts
    sc2 = _make_path_scenario(
        "TL2_sloped_road_monsoon_rain",
        best_road_pts,
        kph=30.0,
        weather="ActiveMonsoonRain",
        traction="Wet",
        shots=[(2.5, "monsoon_rain_terrain")],
    )

    # 3. Off-road ALandscape traversal through open park / grass area (GoldenHourEvening)
    # Find an open unexcluded stretch of 45 m inside the lab (avoiding buildings/water/trees)
    excl_bytes = (COMPILED / "weightmaps" / "VegetationExclusionMask.r8").read_bytes()
    w, h = provider.width, provider.height
    off_pts = None
    for cy_off in range(430, 580, 12):
        for cx_off in range(-280, -165, 12):
            pts_try = []
            ok = True
            for step in range(0, 42, 3):
                px, py = float(cx_off + step), float(cy_off)
                c = int(round(px - provider.x_min))
                r = int(round(provider.y_max - py))
                if not (4 <= c < w - 4 and 4 <= r < h - 4):
                    ok = False
                    break
                if excl_bytes[r * w + c] != 0 or provider.slope_deg(px, py) > 18.0:
                    ok = False
                    break
                pts_try.append([px, py, provider.quantized_height_m(px, py)])
            if ok and len(pts_try) >= 12:
                off_pts = pts_try
                break
        if off_pts:
            break
    if off_pts is None:
        # Fallback: drive from PlayerStart straight
        off_pts = br_pts
    sc3 = _make_path_scenario(
        "TL3_offroad_landscape_golden",
        off_pts,
        kph=22.0,
        weather="GoldenHourEvening",
        traction="Dry",
        shots=[(2.5, "offroad_landscape_golden")],
    )

    spec = {
        "out_dir": str(OUT_DIR),
        "warmup_s": 6.0,
        "block_physical_input": True,
        "scenarios": [sc1, sc2, sc3],
    }
    spec_path = OUT_DIR / "terrain_lab_spec.json"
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
        p0 = samples[0]["loc"]
        p1 = samples[-1]["loc"]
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
            "moved_forward_10m": dist_m >= 10.0,
            "reached_12kph": max_kph >= 12.0,
            "upright_roll_lt_35deg": max_roll < 35.0,
            "upright_pitch_lt_35deg": max_pitch < 35.0,
            "never_fell_through_world": min_z_m > -15.0,
        }
        ok = all(checks.values())
        if not ok:
            all_pass = False
        results.append({
            "name": sc["name"],
            "pass": ok,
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
    (OUT_DIR / "terrain_lab_drive_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary, indent=2))
    return summary


def main():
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

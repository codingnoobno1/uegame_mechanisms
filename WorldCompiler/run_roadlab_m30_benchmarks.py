"""Phase M3.0 Live UE 5.3.2 Runtime Verification & Benchmark Suite.

Executes real GPU 1920x1080 D3D12 SM6 `-game` sessions via UTricityDriveTestSubsystem
strictly on isolated `/Game/Tricity_UT/RoadLab/Maps/*_WP` maps:
  1. Fix 2 Benchmark: LandscapeGridSize=1 (252 m) vs 2 (504 m) vs 4 (1,008 m)
     on identical M3.0 Sector 82A maps (Suite B + horizon visibility captures).
  2. Fix 3 Runtime LOD Proof: 4 progressive distance views (35 m, 220 m, 420 m, 640 m)
     measuring real UE 5.3.2 LOD0 -> LOD1 -> LOD2 transitions on SM_RLM30_Vis_*.
  3. Fix 4 Raised Median Collision Validation: Deliberate 60 km/h & 90 km/h median
     cap mounting/crossing tests on divided RC08 & RC01 carriageways.
  4. Outstanding M2 Cold-Streaming Tests: 200 km/h and max-speed (260 km/h target)
     endurance runs across 5.04 km (5 Macro-Tiles, 20 x 252 m chunks).

Outputs:
  WorldCompiler/design/RoadArchitecture/M3_Delivery/data/roadlab_m30_benchmark_summary.json
  WorldCompiler/design/RoadArchitecture/M3_Delivery/screenshots/*.png
"""
from __future__ import annotations

import json
import math
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Tuple

HERE = Path(__file__).resolve().parent
PROJ_ROOT = HERE.parent
UPROJ = PROJ_ROOT / "amityhorror.uproject"
UE_EDITOR = Path("C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor.exe")
LOCK_PS1 = HERE / "ows_arch" / "unreal_lock.ps1"

ROADS_M30 = HERE / "WorldData" / "Compiled_v3_roadlab_m30_252m" / "mohali_82a_amity"
TERR_82A = HERE / "WorldData" / "Compiled_v3_roadlab_terrain"
ENDURANCE_ROOT = HERE / "WorldData" / "Compiled_v3_roadlab_endurance"

CAP_ROOT = PROJ_ROOT / "Saved" / "TricityCaptures" / "RoadLab_M30"
LOG_DIR = CAP_ROOT / "logs"
OUT_DATA = HERE / "design" / "RoadArchitecture" / "M3_Delivery" / "data"
OUT_SHOTS = HERE / "design" / "RoadArchitecture" / "M3_Delivery" / "screenshots"

sys.path.insert(0, str(HERE))
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402

M = 100.0


def enu_to_ue(x: float, y: float, z: float = 0.0) -> List[float]:
    return [round(x * M, 1), round(-y * M, 1), round(z * M, 1)]


def enu_yaw_to_ue(a: Tuple[float, float], b: Tuple[float, float]) -> float:
    return round(-math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 2)


def _load_lanes(path: Path) -> List[Dict[str, Any]]:
    return json.loads(path.read_text(encoding="utf-8"))["lanes"]


def _chain_straight(lanes: List[Dict[str, Any]], start_id: str, max_legs: int = 14) -> List[Tuple[float, float, float]]:
    by_id = {l["id"]: l for l in lanes}
    by_from: Dict[int, List[Dict[str, Any]]] = {}
    for l in lanes:
        by_from.setdefault(l["from_node"], []).append(l)

    cur = by_id[start_id]
    suffix = start_id.rsplit(":", 1)[-1]
    pts = [tuple(p) for p in cur["points"]]
    used = {cur["id"]}
    for _ in range(max_legs - 1):
        cands = [c for c in by_from.get(cur["to_node"], []) if c["id"] not in used]
        if not cands:
            break
        p0, p1 = cur["points"][-2], cur["points"][-1]
        vx, vy = p1[0] - p0[0], p1[1] - p0[1]
        vn = max(1e-6, math.hypot(vx, vy))
        vx /= vn
        vy /= vn

        def _score(c):
            q0, q1 = c["points"][0], c["points"][1]
            wx, wy = q1[0] - q0[0], q1[1] - q0[1]
            wn = max(1e-6, math.hypot(wx, wy))
            dot = (vx * wx + vy * wy) / wn
            same_sfx = 1 if c["id"].endswith(":" + suffix) else 0
            return (same_sfx if dot > 0.90 else 0, dot)

        best = max(cands, key=_score)
        q0, q1 = best["points"][0], best["points"][1]
        wn = max(1e-6, math.hypot(q1[0] - q0[0], q1[1] - q0[1]))
        if ((vx * (q1[0] - q0[0]) + vy * (q1[1] - q0[1])) / wn) < 0.85:
            break
        pts.extend(tuple(p) for p in best["points"][1:])
        used.add(best["id"])
        cur = best
    return pts


def _resample(pts: List[Tuple[float, float, float]], step_m: float = 12.0) -> List[Tuple[float, float, float]]:
    out = [pts[0]]
    acc = 0.0
    for i in range(1, len(pts)):
        d = math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1])
        acc += d
        if acc >= step_m or i == len(pts) - 1:
            out.append(pts[i])
            acc = 0.0
    return out


def _first_lane_id(lanes: List[Dict[str, Any]], way_prefix: str, suffix: str = ":f0") -> str:
    for l in lanes:
        lid = l["id"]
        if lid.startswith(way_prefix) and lid.endswith(suffix):
            return lid
    for l in lanes:
        if l["id"].startswith(way_prefix):
            return l["id"]
    return lanes[0]["id"]


def _build_lgs_suite_spec(lgs_tag: str, out_dir: Path, lanes82: List[Dict[str, Any]]) -> Dict[str, Any]:
    # 1. ColdStart on RC08 straight
    cold_pts = _resample(_chain_straight(lanes82, _first_lane_id(lanes82, "osm_way_501699867"), 3), 15.0)
    # 2. High-speed 1,240 m corridor crossing X=0 Macro-Tile boundary
    hs_pts = _resample(_chain_straight(lanes82, _first_lane_id(lanes82, "osm_way_383639361"), 14), 20.0)
    # 3. Median mount & recovery along divided RC08 osm_way_383639361!
    # Shift laterally right (-Y relative to travel dir, ~4.0 m -> onto the raised median cap!) for middle section then return
    med_pts = []
    for idx, p in enumerate(hs_pts[:24]):
        px, py, pz = p
        if 4 <= idx <= 12:
            # Compute unit right vector along corridor
            q = hs_pts[min(idx + 1, len(hs_pts) - 1)]
            dx, dy = q[0] - px, q[1] - py
            dn = max(1e-6, math.hypot(dx, dy))
            rx, ry = dy / dn, -dx / dn  # right-hand normal in ENU
            # Smoothly mount onto raised median (+4.1 m right from :f0 center) and return
            u = 1.0 if 6 <= idx <= 10 else 0.5
            px += rx * 4.1 * u
            py += ry * 4.1 * u
        med_pts.append((px, py, pz))

    # 4. Far cold teleport at east edge (+856, +190) — tests LandscapeGridSize horizon visibility!
    far_lane = min(lanes82, key=lambda l: math.hypot(l["points"][0][0] - 856.0, l["points"][0][1] - 190.0))
    far_pts = _resample([tuple(p) for p in far_lane["points"]], 10.0)

    scenarios = [
        {
            "name": "M_B1_ColdStart",
            "use_player_start": True,
            "settle_s": 0.30,
            "duration_s": 15.0,
            "stop_s": 2.5,
            "path": [[round(p[0] * M, 1), round(-p[1] * M, 1), 60.0] for p in cold_pts[1:]],
            "shots": [{"t": 6.0, "name": f"m30_{lgs_tag}_coldstart"}],
            "weather_preset": "ClearSummerDay",
            "traction_mode": "Dry",
            "fps_cap": 0,
        },
        {
            "name": "M_B2_HighSpeed_165kph_MacroTile",
            "start": enu_to_ue(hs_pts[0][0], hs_pts[0][1], hs_pts[0][2] + 0.85),
            "yaw": enu_yaw_to_ue(hs_pts[0], hs_pts[1]),
            "settle_s": 1.2,
            "duration_s": 33.0,
            "stop_s": 4.0,
            "path": [[round(p[0] * M, 1), round(-p[1] * M, 1), 165.0] for p in hs_pts[1:]],
            "shots": [
                {"t": 6.0, "name": f"m30_{lgs_tag}_hs_accel"},
                {"t": 17.0, "name": f"m30_{lgs_tag}_hs_macrotile"},
                {"t": 26.0, "name": f"m30_{lgs_tag}_hs_horizon"},
            ],
            "weather_preset": "ClearSummerDay",
            "traction_mode": "Dry",
            "fps_cap": 0,
        },
        {
            "name": "M_B3_RaisedMedian_Mount_60kph",
            "start": enu_to_ue(med_pts[0][0], med_pts[0][1], med_pts[0][2] + 0.85),
            "yaw": enu_yaw_to_ue(med_pts[0], med_pts[1]),
            "settle_s": 1.2,
            "duration_s": 24.0,
            "stop_s": 3.0,
            "path": [[round(p[0] * M, 1), round(-p[1] * M, 1), 60.0] for p in med_pts[1:]],
            "shots": [
                {"t": 6.0, "name": f"m30_{lgs_tag}_median_mount"},
                {"t": 11.0, "name": f"m30_{lgs_tag}_median_recovery"},
            ],
            "weather_preset": "ClearSummerDay",
            "traction_mode": "Dry",
            "fps_cap": 0,
        },
        {
            "name": "M_B4_FarEdge_HorizonCheck",
            "start": enu_to_ue(far_pts[0][0], far_pts[0][1], far_pts[0][2] + 0.85),
            "yaw": enu_yaw_to_ue(far_pts[0], far_pts[min(1, len(far_pts) - 1)]),
            "settle_s": 0.40,
            "duration_s": 8.0,
            "stop_s": 2.0,
            "path": [[round(p[0] * M, 1), round(-p[1] * M, 1), 65.0] for p in far_pts[1:]],
            "shots": [{"t": 2.5, "name": f"m30_{lgs_tag}_far_edge"}],
            "weather_preset": "ClearSummerDay",
            "traction_mode": "Dry",
            "fps_cap": 0,
        },
    ]
    return {
        "label": f"M30_LGS_Benchmark_{lgs_tag}",
        "out_dir": str(out_dir),
        "warmup_s": 4.0,
        "block_physical_input": True,
        "lod_mesh_prefix": "SM_RLM30_Vis",
        "scenarios": scenarios,
    }


def _build_lod_views_spec(out_dir: Path) -> Dict[str, Any]:
    # Target center chunk C252_p0000_p0000 at ENU (126, 126, 1.5) -> UE (12600, -12600, 150)
    cx, cy, cz = 126.0, 126.0, 1.5
    views = []
    for name, dist_m, z_off in [
        ("m30_lod_near_35m", 35.0, 12.0),
        ("m30_lod_mid_220m", 220.0, 48.0),
        ("m30_lod_far_420m", 420.0, 95.0),
        ("m30_lod_vfar_640m", 640.0, 145.0),
        ("m30_median_closeup", 18.0, 6.0),
    ]:
        if name == "m30_median_closeup":
            # Look directly at divided RC08 raised median cap along osm_way_383639361!
            loc = enu_to_ue(-175.0, -895.0, 7.5)
            look = enu_to_ue(-135.0, -868.0, 1.2)
        else:
            loc = enu_to_ue(cx - dist_m * 0.707, cy - dist_m * 0.707, cz + z_off)
            look = enu_to_ue(cx, cy, cz)
        views.append({
            "name": name,
            "loc": loc,
            "look_at": look,
            "fov": 70.0,
            "settle_s": 2.5,
            "measure_s": 2.0,
            "weather_preset": "ClearSummerDay",
            "fps_cap": 0,
        })
    return {
        "label": "M30_LOD_Views_252m",
        "out_dir": str(out_dir),
        "warmup_s": 4.0,
        "probe_only": True,
        "block_physical_input": True,
        "lod_mesh_prefix": "SM_RLM30_Vis",
        "views": views,
    }


def _build_endurance_spec(out_dir: Path) -> Dict[str, Any]:
    prov = TerrainElevationProvider.from_dir(ENDURANCE_ROOT / "terrain")

    def _pt(x_m: float, y_m: float, kph: float) -> List[float]:
        return [round(x_m * M, 1), round(-y_m * M, 1), kph]

    # Straight 4,600 m path along EB RC01 lane (y = +5.5 m ENU) across 5 Macro-Tiles (X = 1008, 2016, 3024, 4032 m!)
    path_200 = [_pt(x, 5.5, 200.0) for x in range(120, 4700, 40)]
    path_260 = [_pt(x, 5.5, 265.0) for x in range(120, 4750, 40)]

    # Deliberate 90 km/h raised median crossing & recovery on 4.0 m RC01 median (y=+5.5 -> y=0.0 -> y=+5.5)
    path_med = []
    for x in range(120, 1400, 25):
        if 350 <= x <= 750:
            y = 0.0  # right on top of the +12 cm raised median cap!
        elif 275 <= x < 350 or 750 < x <= 825:
            y = 2.6  # crossing the beveled median_kerb!
        else:
            y = 5.5
        path_med.append(_pt(x, y, 90.0))

    z_start = prov.quantized_height_m(60.0, 5.5)
    scenarios = [
        {
            "name": "E1_ColdStream_200kph_5km",
            "use_player_start": True,
            "settle_s": 0.30,
            "duration_s": 90.0,
            "stop_s": 4.0,
            "path": path_200,
            "shots": [
                {"t": 12.0, "name": "endurance_200kph_accel"},
                {"t": 35.0, "name": "endurance_200kph_cruise_mt3"},
                {"t": 65.0, "name": "endurance_200kph_mt5"},
            ],
            "weather_preset": "ClearSummerDay",
            "traction_mode": "Dry",
            "fps_cap": 0,
        },
        {
            "name": "E2_ColdStream_260kph_MaxThrottle_5km",
            "start": enu_to_ue(60.0, 5.5, z_start + 0.90),
            "yaw": 0.0,
            "settle_s": 0.40,
            "duration_s": 85.0,
            "stop_s": 4.0,
            "path": path_260,
            "shots": [
                {"t": 15.0, "name": "endurance_260_accel"},
                {"t": 40.0, "name": "endurance_260_vmax_mt3"},
                {"t": 65.0, "name": "endurance_260_mt5"},
            ],
            "weather_preset": "ClearSummerDay",
            "traction_mode": "Dry",
            "fps_cap": 0,
        },
        {
            "name": "E3_RC01_RaisedMedian_Impact_90kph",
            "start": enu_to_ue(60.0, 5.5, z_start + 0.90),
            "yaw": 0.0,
            "settle_s": 0.80,
            "duration_s": 55.0,
            "stop_s": 3.0,
            "path": path_med,
            "shots": [
                {"t": 12.0, "name": "endurance_median_kerb_hit"},
                {"t": 22.0, "name": "endurance_median_cap_ride"},
                {"t": 34.0, "name": "endurance_median_recovery"},
            ],
            "weather_preset": "ClearSummerDay",
            "traction_mode": "Dry",
            "fps_cap": 0,
        },
    ]
    return {
        "label": "M30_Endurance_200_260kph",
        "out_dir": str(out_dir),
        "warmup_s": 4.0,
        "block_physical_input": True,
        "lod_mesh_prefix": "SM_RLEnd_Vis",
        "scenarios": scenarios,
    }


def _summarize_scenario(sc: Dict[str, Any]) -> Dict[str, Any]:
    samps = [s for s in sc.get("samples", []) if s.get("phase") == "run"]
    if not samps:
        samps = sc.get("samples", [])
    fs = sc.get("frame_stats", {})

    kphs = [float(s.get("kph", 0.0)) for s in samps]
    rolls = [abs(float(s.get("rot", [0, 0, 0])[2])) for s in samps]
    pitches = [abs(float(s.get("rot", [0, 0, 0])[1])) for s in samps]
    zs = [float(s.get("loc", [0, 0, 0])[2]) * 0.01 for s in samps]
    # Vertical acceleration from vz finite difference (20 Hz -> dt=0.05s)
    azs = []
    for i in range(1, len(samps)):
        dt = max(1e-3, float(samps[i].get("t", 0.0)) - float(samps[i - 1].get("t", 0.0)))
        vz0 = float(samps[i - 1].get("vel", [0, 0, 0])[2]) * 0.01
        vz1 = float(samps[i].get("vel", [0, 0, 0])[2]) * 0.01
        azs.append(abs((vz1 - vz0) / dt))
    azs_sorted = sorted(azs) if azs else [0.0]

    dist_m = 0.0
    for i in range(1, len(samps)):
        a, b = samps[i - 1].get("loc", [0, 0, 0]), samps[i].get("loc", [0, 0, 0])
        dist_m += math.hypot(b[0] - a[0], b[1] - a[1]) * 0.01

    w4 = sum(1 for s in samps if int(s.get("wheels_in_contact", 0)) >= 4)
    w_any = sum(1 for s in samps if int(s.get("wheels_in_contact", 0)) >= 1)
    on_col = sum(1 for s in samps if "_Col_" in str(s.get("surface_actor", "")))
    on_ls = sum(1 for s in samps if "Landscape" in str(s.get("surface_actor", "")))
    no_surf = len(samps) - on_col - on_ls
    n = max(1, len(samps))

    return {
        "name": sc.get("name"),
        "path_completed": bool(sc.get("path_completed", False)),
        "path_done_t_s": round(float(sc.get("path_done_t", -1.0)), 2),
        "distance_m": round(dist_m, 1),
        "max_kph": round(max(kphs), 1) if kphs else 0.0,
        "avg_kph": round(statistics.mean(kphs), 1) if kphs else 0.0,
        "max_abs_roll_deg": round(max(rolls), 2) if rolls else 0.0,
        "max_abs_pitch_deg": round(max(pitches), 2) if pitches else 0.0,
        "z_range_m": [round(min(zs), 2), round(max(zs), 2)] if zs else [0.0, 0.0],
        "vertical_accel_max_m_s2": round(max(azs_sorted), 2),
        "vertical_accel_p95_m_s2": round(azs_sorted[min(len(azs_sorted) - 1, int(len(azs_sorted) * 0.95))], 2),
        "wheels_4_contact_pct": round(100.0 * w4 / n, 1),
        "wheels_any_contact_pct": round(100.0 * w_any / n, 1),
        "on_road_col_pct": round(100.0 * on_col / n, 1),
        "on_landscape_pct": round(100.0 * on_ls / n, 1),
        "no_surface_pct": round(100.0 * no_surf / n, 1),
        "total_chassis_hits": int(sc.get("total_chassis_hits", 0)),
        "avg_fps": round(float(fs.get("gameplay_avg_fps", fs.get("avg_fps", 0.0))), 1),
        "low_1pct_fps": round(float(fs.get("gameplay_1pct_low_fps", fs.get("true_1pct_low_fps", 0.0))), 1),
        "frame_ms_avg": round(float(fs.get("gameplay_wall_ms_avg", fs.get("wall_frame_ms_avg", 0.0))), 2),
        "frame_ms_p95": round(float(fs.get("gameplay_wall_ms_p95", fs.get("wall_frame_ms_p95", 0.0))), 2),
        "frame_ms_p99": round(float(fs.get("gameplay_wall_ms_p99", fs.get("wall_frame_ms_p99", 0.0))), 2),
        "gpu_ms_avg": round(float(fs.get("gpu_ms_avg", 0.0)), 2),
        "game_ms_avg": round(float(fs.get("game_ms_avg", 0.0)), 2),
        "render_ms_avg": round(float(fs.get("render_ms_avg", 0.0)), 2),
        "draw_calls_avg": round(float(fs.get("draw_calls_avg", 0.0)), 1),
        "draw_calls_max": int(fs.get("draw_calls_max", 0)),
        "peak_ram_mb": round(float(fs.get("peak_process_ram_mb", fs.get("process_ram_mb", 0.0))), 1),
        "vram_mb": round(float(fs.get("dxgi_vram_used_mb", 0.0)), 1),
        "wp_incomplete_frames": int(fs.get("wp_incomplete_frames", 0)),
        "hitches_33ms": int(fs.get("gameplay_hitches_over_33ms", fs.get("hitches_over_33ms", 0))),
        "hitches_50ms": int(fs.get("gameplay_hitches_over_50ms", fs.get("hitches_over_50ms", 0))),
    }


def _run_ue_session(map_path: str, spec: Dict[str, Any], out_dir: Path, log_name: str, skip_lock: bool = False) -> Dict[str, Any]:
    out_dir.mkdir(parents=True, exist_ok=True)
    LOG_DIR.mkdir(parents=True, exist_ok=True)
    spec_path = out_dir / "spec.json"
    spec_path.write_text(json.dumps(spec, indent=2), encoding="utf-8")
    log_path = LOG_DIR / log_name

    cmd = [
        str(UE_EDITOR),
        str(UPROJ),
        map_path,
        "-game",
        f"-TricityDriveTest={spec_path}",
        "-TricityEnvDirector",
        "-NoAmityStartMenu",
        "-unattended",
        "-nosplash",
        "-noxgeshadercompile",
        "-nop4",
        "-ResX=1920",
        "-ResY=1080",
        "-Windowed",
        f"-abslog={log_path}",
    ]
    print(f"[M30Bench] Running {map_path} ({spec['label']})...")
    t0 = time.time()
    p = subprocess.Popen(cmd)
    if not skip_lock:
        subprocess.run(
            ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(LOCK_PS1),
             "-Action", "attach", "-Owner", "antigravity-m30", "-UnrealPid", str(p.pid)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
    rc = p.wait()
    dt = round(time.time() - t0, 1)
    print(f"[M30Bench] Finished {spec['label']} exit={rc} in {dt}s")
    if rc != 0:
        raise RuntimeError(f"UE session failed for {spec['label']} (exit={rc}, log={log_path})")

    # Check MapCheck errors in runtime log!
    log_txt = log_path.read_text(encoding="utf-8", errors="ignore")
    invalid_grid_lines = [ln for ln in log_txt.splitlines() if "invalid runtime grid" in ln.lower()]

    raw_p = out_dir / "raw_results.json"
    raw = json.loads(raw_p.read_text(encoding="utf-8"))

    # Copy screenshots to M3_Delivery/screenshots
    OUT_SHOTS.mkdir(parents=True, exist_ok=True)
    shots_dir = out_dir / "shots"
    copied_shots = []
    if shots_dir.exists():
        for png in sorted(shots_dir.glob("*.png")):
            dst = OUT_SHOTS / png.name
            shutil.copy2(png, dst)
            copied_shots.append(png.name)

    return {
        "raw": raw,
        "elapsed_s": dt,
        "invalid_runtime_grid_log_count": len(invalid_grid_lines),
        "invalid_runtime_grid_sample": invalid_grid_lines[:5],
        "screenshots": copied_shots,
    }


def main():
    skip_lock = "--skip-lock" in sys.argv
    lanes82 = _load_lanes(ROADS_M30 / "navigation" / "lanes_3d.json")

    acquired = False
    if not skip_lock:
        r = subprocess.run([
            "powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(LOCK_PS1),
            "-Action", "acquire", "-Owner", "antigravity-m30", "-Purpose", "M3.0 RoadLab Fixes & Endurance Benchmarks",
        ])
        if r.returncode != 0:
            raise SystemExit(f"Could not acquire UNREAL_EXCLUSIVE.lock (exit={r.returncode})")
        acquired = True

    try:
        summary: Dict[str, Any] = {
            "engine_version": "5.3.2",
            "lgs_comparison": {},
            "lod_views": {},
            "endurance_200_260": {},
        }

        # 1. Fix 2: LandscapeGridSize=1 vs 2 vs 4 on identical M3.0 Sector 82A WP maps
        for lgs in (1, 2, 4):
            tag = f"LGS{lgs}"
            mp = f"/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_{tag}_Src_WP"
            od = CAP_ROOT / f"Suite_M30_{tag}"
            spec = _build_lgs_suite_spec(tag, od, lanes82)
            res = _run_ue_session(mp, spec, od, f"m30_{tag}.log", skip_lock=skip_lock)
            sc_sums = [_summarize_scenario(s) for s in res["raw"].get("scenarios", [])]
            summary["lgs_comparison"][tag] = {
                "landscape_grid_size": lgs,
                "proxy_size_m": lgs * 252,
                "map": mp,
                "invalid_runtime_grid_errors": res["invalid_runtime_grid_log_count"],
                "scenarios": sc_sums,
                "aggregate": {
                    "avg_fps_mean": round(statistics.mean(s["avg_fps"] for s in sc_sums), 1),
                    "low_1pct_fps_mean": round(statistics.mean(s["low_1pct_fps"] for s in sc_sums), 1),
                    "frame_ms_avg_mean": round(statistics.mean(s["frame_ms_avg"] for s in sc_sums), 2),
                    "gpu_ms_avg_mean": round(statistics.mean(s["gpu_ms_avg"] for s in sc_sums), 2),
                    "game_ms_avg_mean": round(statistics.mean(s["game_ms_avg"] for s in sc_sums), 2),
                    "draw_calls_avg_mean": round(statistics.mean(s["draw_calls_avg"] for s in sc_sums), 1),
                    "total_wp_incomplete_frames": sum(s["wp_incomplete_frames"] for s in sc_sums),
                    "total_hitches_33ms": sum(s["hitches_33ms"] for s in sc_sums),
                    "total_chassis_hits": sum(s["total_chassis_hits"] for s in sc_sums),
                    "all_completed": all(s["path_completed"] for s in sc_sums),
                },
                "screenshots": res["screenshots"],
            }

        # 2. Fix 3: Live Runtime Road LOD Transitions (35 m -> 220 m -> 420 m -> 640 m)
        od_lod = CAP_ROOT / "Suite_M30_LOD_Views"
        res_lod = _run_ue_session(
            "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_M30_LGS2_Src_WP",
            _build_lod_views_spec(od_lod),
            od_lod,
            "m30_lod_views.log",
            skip_lock=skip_lock,
        )
        summary["lod_views"] = {
            "invalid_runtime_grid_errors": res_lod["invalid_runtime_grid_log_count"],
            "views": res_lod["raw"].get("views", []),
            "screenshots": res_lod["screenshots"],
        }

        # 3. Outstanding M2 Requirement: 200 km/h & 260 km/h Cold-Streaming Endurance + RC01 Median Impact
        od_end = CAP_ROOT / "Suite_M30_Endurance_5km"
        res_end = _run_ue_session(
            "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_Endurance_252m_Src_WP",
            _build_endurance_spec(od_end),
            od_end,
            "m30_endurance_5km.log",
            skip_lock=skip_lock,
        )
        end_sums = [_summarize_scenario(s) for s in res_end["raw"].get("scenarios", [])]
        summary["endurance_200_260"] = {
            "map": "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_Endurance_252m_Src_WP",
            "invalid_runtime_grid_errors": res_end["invalid_runtime_grid_log_count"],
            "scenarios": end_sums,
            "screenshots": res_end["screenshots"],
        }

        OUT_DATA.mkdir(parents=True, exist_ok=True)
        out_p = OUT_DATA / "roadlab_m30_benchmark_summary.json"
        out_p.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(f"[M30Bench] ALL M3.0 BENCHMARKS COMPLETE -> {out_p}")
    finally:
        if acquired:
            subprocess.run([
                "powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(LOCK_PS1),
                "-Action", "release", "-Owner", "antigravity-m30",
            ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


if __name__ == "__main__":
    main()

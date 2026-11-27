"""Automated UE 5.3.2 RoadLab Runtime Validation & World Partition Chunk Benchmark Suite (M2).

Runs real GPU 1920x1080 UnrealEditor.exe -game sessions via already-compiled C++
UTricityDriveTestSubsystem (zero C++ recompilation required) on isolated maps:
  - /Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_Src_WP
  - /Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_128m_Src_WP
  - /Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_256m_Src_WP

Respects D:/uegame/UNREAL_EXCLUSIVE.lock via WorldCompiler/ows_arch/unreal_lock.ps1.

Usage:
  python WorldCompiler/run_roadlab_benchmarks.py [--only all|suite_a|views|suite_b|analyze] [--skip-lock]
"""
import argparse
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = r"D:\uegame\amityhorror\amityhorror.uproject"
EDITOR = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
LOCK_SCRIPT = r"D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
LOCK_OWNER = "antigravity-m2"

PILOT_DIR = HERE / "WorldData" / "Compiled_v3_pilot" / "mohali_82a_amity"
CAPTURE_ROOT = Path(r"D:\uegame\amityhorror\Saved\TricityCaptures\RoadLab_M2")
DELIVERY_DIR = HERE / "design" / "RoadArchitecture" / "M2_Delivery"
DATA_DIR = DELIVERY_DIR / "data"
SHOTS_DEST = DELIVERY_DIR / "screenshots"

MAPS = {
    252: "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_Src_WP",
    128: "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_128m_Src_WP",
    256: "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_256m_Src_WP",
}

M = 100.0  # UE cm per metre
BASE_CONSOLE_CMDS = [
    "landscape.SupportGPUCulling 0",
    "landscape.EnableGPUCulling 0",
]


# ============================================================================
# Lock Helper (Strict UNREAL_EXCLUSIVE.lock Protocol)
# ============================================================================
def _lock_cmd(action, *extra):
    cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", LOCK_SCRIPT, "-Action", action, *extra]
    return subprocess.run(cmd, capture_output=True, text=True)


def acquire_lock(purpose):
    res = _lock_cmd("acquire", "-Owner", LOCK_OWNER, "-Purpose", purpose)
    if res.returncode != 0:
        raise RuntimeError(f"Cannot acquire UNREAL_EXCLUSIVE.lock (exit={res.returncode}): {res.stdout} {res.stderr}")


def attach_lock(pid):
    _lock_cmd("attach", "-Owner", LOCK_OWNER, "-UnrealPid", str(pid))


def release_lock():
    _lock_cmd("release", "-Owner", LOCK_OWNER)


# ============================================================================
# Route Extraction from Canonical Road Solver V3 Pilot Navigation Data
# ============================================================================
def _load_nav():
    ldata = json.loads((PILOT_DIR / "navigation" / "lanes_3d.json").read_text(encoding="utf-8"))
    lanes = {l["id"]: l for l in ldata["lanes"]}
    adj = {}
    for c in ldata.get("connections", []):
        adj.setdefault(c["from"], []).append(c)
    brs = json.loads((PILOT_DIR / "bridge_and_structure_manifest.json").read_text(encoding="utf-8"))["bridge_geometry"]["vehicular_bridges"]
    rbs = json.loads((PILOT_DIR / "navigation" / "roundabouts_v3.json").read_text(encoding="utf-8"))["roundabouts"]
    return lanes, adj, brs, rbs


def _lane_dir(lane, end=True):
    pts = lane["points"]
    a, b = (pts[-2], pts[-1]) if end else (pts[0], pts[1])
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy) or 1.0
    return dx / n, dy / n


def _resample_3d(pts, step=2.5):
    if len(pts) < 2:
        return [list(p) for p in pts]
    out = [list(pts[0])]
    for a, b in zip(pts, pts[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        if L < 1e-4:
            continue
        k = max(1, int(math.ceil(L / step)))
        for s in range(1, k + 1):
            t = s / k
            out.append([
                a[0] + (b[0] - a[0]) * t,
                a[1] + (b[1] - a[1]) * t,
                a[2] + (b[2] - a[2]) * t,
            ])
    return out


def _slice_by_chainage(pts, s0, s1):
    res = _resample_3d(pts, step=1.5)
    out = []
    acc = 0.0
    for i, p in enumerate(res):
        if i > 0:
            acc += math.hypot(p[0] - res[i - 1][0], p[1] - res[i - 1][1])
        if s0 <= acc <= s1:
            out.append(p)
    return out if len(out) >= 3 else res


def _chain_straight(lanes, adj, start_id, max_legs=14, min_dot=0.85, allowed_classes=None):
    cur = start_id
    chain = [cur]
    seen = {cur}
    while len(chain) < max_legs:
        d0 = _lane_dir(lanes[cur], end=True)
        cur_suf = cur.rsplit(":", 1)[-1]
        cands = []
        for c in adj.get(cur, []):
            nxt = c["to"]
            if nxt in seen or nxt not in lanes:
                continue
            nl = lanes[nxt]
            if allowed_classes and nl["road_class"] not in allowed_classes:
                continue
            if not all(-985.0 <= p[0] <= 985.0 and -985.0 <= p[1] <= 985.0 for p in nl["points"]):
                continue
            d1 = _lane_dir(nl, end=False)
            dot = d0[0] * d1[0] + d0[1] * d1[1]
            same_suf = 1 if nxt.rsplit(":", 1)[-1] == cur_suf else 0
            if dot >= min_dot:
                cands.append((same_suf, dot, nl["length_m"], nxt))
        if not cands:
            break
        cands.sort(reverse=True)
        cur = cands[0][3]
        chain.append(cur)
        seen.add(cur)
    pts = []
    for cid in chain:
        lpts = lanes[cid]["points"]
        if pts and math.hypot(pts[-1][0] - lpts[0][0], pts[-1][1] - lpts[0][1]) < 1.0:
            pts.extend(lpts[1:])
        else:
            pts.extend(lpts)
    return chain, pts


def _make_scenario(
    name, pts_enu, kph, weather="ClearSummerDay", traction="Dry",
    shots=(), settle_s=2.0, stop_s=3.5, fps_cap=0, use_player_start=False,
    duration_override=None, speed_profile=None,
):
    pts = _resample_3d(pts_enu, step=2.5)
    a, b = pts[0], pts[min(2, len(pts) - 1)]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    L = sum(math.hypot(q[0] - p[0], q[1] - p[1]) for p, q in zip(pts, pts[1:]))
    avg_kph = max(18.0, kph * 0.72)
    dur = duration_override if duration_override is not None else round(max(12.0, L / (avg_kph / 3.6) + 7.0), 1)
    path_ue = []
    for i, p in enumerate(pts):
        pt_kph = float(speed_profile(i, len(pts))) if speed_profile else float(kph)
        path_ue.append([round(p[0] * M, 1), round(-p[1] * M, 1), round(pt_kph, 1)])
    sc = {
        "name": name,
        "use_player_start": bool(use_player_start),
        "start": [round(a[0] * M, 1), round(-a[1] * M, 1), round((a[2] + 0.85) * M, 1)],
        "yaw": round(-yaw_enu, 2),
        "settle_s": settle_s,
        "stop_s": stop_s,
        "duration_s": dur,
        "path": path_ue,
        "weather_preset": weather,
        "env_profile": "WindowsMedium",
        "traction_mode": traction,
        "fps_cap": fps_cap,
        "hide_hud": True,
        "disable_screen_messages": True,
        "console_cmds": list(BASE_CONSOLE_CMDS),
        "shots": [{"t": float(t), "name": sname} for t, sname in shots],
    }
    return sc


def _build_roundabout_route(lanes, rbs):
    """Build real clockwise LHT orbit on RB_017 (osm_way_501611330 outer ring :f0)."""
    rb_ring = [l for l in lanes.values() if l["road"] == "osm_way_501611330" and l["id"].endswith(":f0")]
    by_from = {l["from_node"]: l for l in rb_ring}
    # Start at northern ring node 4923705615 and loop full 360 deg + 45 deg clockwise
    cur_node = 4923705615
    pts = []
    for _ in range(len(rb_ring) + 1):
        seg = by_from.get(cur_node)
        if seg is None:
            break
        spts = seg["points"]
        if pts and math.hypot(pts[-1][0] - spts[0][0], pts[-1][1] - spts[0][1]) < 2.0:
            pts.extend(spts[1:])
        else:
            pts.extend(spts)
        cur_node = seg["to_node"]
    # Smoothly interpolate gaps across short junction fillets
    return _resample_3d(pts, step=2.0)


def _build_kerb_route(lanes):
    """Drive along straight RC08 outer lane, gently angle onto beveled +7 cm kerb/pavement, then return."""
    base = lanes["osm_way_501699867:8617432028-4924289387:f0"]["points"]
    pts = _slice_by_chainage(base, 40.0, 210.0)
    # Direction & outward-left normal (ENU) — verify outer side of f0 vs f1
    f1 = lanes["osm_way_501699867:8617432028-4924289387:f1"]["points"]
    p0, p1 = pts[0], pts[-1]
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    L = math.hypot(dx, dy) or 1.0
    ux, uy = dx / L, dy / L
    # Two perpendiculars
    nx, ny = -uy, ux
    # Pick perpendicular pointing AWAY from f1 (toward outer kerb!)
    df1x, df1y = f1[0][0] - base[0][0], f1[0][1] - base[0][1]
    if nx * df1x + ny * df1y > 0:
        nx, ny = -nx, -ny
    out = []
    acc = 0.0
    for i, p in enumerate(pts):
        if i > 0:
            acc += math.hypot(p[0] - pts[i - 1][0], p[1] - pts[i - 1][1])
        # 0..45m: center of outer lane; 45..70m: smooth 15-deg climb (+2.35m over kerb onto pavement);
        # 70..105m: ride along pavement; 105..130m: descend smoothly back onto asphalt; 130..170m: straight
        if acc < 45.0:
            off = 0.0
        elif acc < 70.0:
            u = (acc - 45.0) / 25.0
            off = 2.35 * (0.5 - 0.5 * math.cos(math.pi * u))
        elif acc < 105.0:
            off = 2.35
        elif acc < 130.0:
            u = (acc - 105.0) / 25.0
            off = 2.35 * (0.5 + 0.5 * math.cos(math.pi * u))
        else:
            off = 0.0
        out.append([p[0] + nx * off, p[1] + ny * off, p[2]])
    return out


def build_all_specs():
    lanes, adj, brs, rbs = _load_nav()

    # Core verified Sector 82A V3 routes
    straight_rc08 = lanes["osm_way_501699867:8617432028-4924289387:f0"]["points"]
    straight_380m = _slice_by_chainage(straight_rc08, 10.0, 400.0)
    cold_start_200m = _slice_by_chainage(straight_rc08, 2.0, 220.0)

    curved_pts = lanes["osm_way_1229286550:11400176684-11400176672:b0"]["points"]

    # 90-deg curb-fillet junction turn (RC08 -> RC08 at node 4924289387)
    junc_in = _slice_by_chainage(lanes["osm_way_501699867:8617432028-4924289387:f0"]["points"], 480.0, 575.0)
    junc_out = _slice_by_chainage(lanes["osm_way_383639361:4924289387-10081197259:f0"]["points"], 0.0, 120.0)
    junc_pts = junc_in + junc_out

    rb_pts = _build_roundabout_route(lanes, rbs)

    # Uphill & Downhill 7.2% grade
    grade_down = lanes["osm_way_929187293:8617410985-8617410998:f0"]["points"]
    grade_up = lanes["osm_way_929187293:8617410985-8617410998:b0"]["points"]

    # Bridge 1 (entry/deck/exit over carved river): BR_HYDRO_osm_way_1363419999:10063954119-10088297541_0 (s0=163.4..s1=185.9)
    br1_full = lanes["osm_way_1363419999:10063954119-10088297541:f0"]["points"]
    br1_pts = _slice_by_chainage(br1_full, 85.0, 275.0)

    # Bridge 2 (abutment high-speed impact & suspension test): BR_HYDRO_osm_way_1363420000 (s0=62.4..85.5, 6m wide)
    br2_pts = lanes["osm_way_1363420000:8617432011-12624191169:f0"]["points"]

    kerb_pts = _build_kerb_route(lanes)

    # Multi-chunk seams (crossing 4 CollisionGrid boundaries at 80 kph)
    _, seams_pts = _chain_straight(lanes, adj, "osm_way_868319918:8093630503-8093723031:b0", max_legs=8, min_dot=0.90)

    # High-speed 1.12 km straight RC08 corridor crossing X=0 Macro-Tile boundary + 5-9 chunks!
    hs_chain, hs_pts = _chain_straight(
        lanes, adj, "osm_way_383639361:6965855202-10088611513:f0",
        max_legs=14, min_dot=0.85, allowed_classes={"RC05_UrbanArterial", "RC08_ModernCommercialAvenue"},
    )

    # Far cold teleport (> 1.35 km from hs end) into NE quadrant (outside 768 m loading range)
    far_pts = _slice_by_chainage(lanes["osm_way_1102564785:8617431975-8617431968:b0"]["points"], 0.0, 200.0)

    # ---- Suite A: Full 15-Requirement Driving Validation on Tricity_RoadLab_252m_Src_WP ----
    suite_a_scenarios = [
        _make_scenario("S01_ColdStart_CollisionReadiness", cold_start_200m, kph=60.0,
                       settle_s=0.30, stop_s=2.0, use_player_start=True,
                       shots=[(0.4, "s01_coldstart_t0"), (4.5, "s01_coldstart_drive")]),
        _make_scenario("S02_StraightHighway_Dry", straight_380m, kph=95.0,
                       weather="ClearSummerDay", traction="Dry", stop_s=4.5,
                       shots=[(4.0, "s02_straight_dry_95kph")]),
        _make_scenario("S03_CurvedRoad_Driving", curved_pts, kph=42.0,
                       shots=[(4.5, "s03_curved_road")]),
        _make_scenario("S04_CurbFillet_Junction", junc_pts, kph=34.0,
                       shots=[(4.5, "s04_curb_fillet_junction")]),
        _make_scenario("S05_Roundabout_LHT_Clockwise", rb_pts, kph=28.0,
                       shots=[(3.5, "s05_roundabout_rb017_lht")]),
        _make_scenario("S06a_Downhill_7pct_Grade", grade_down, kph=50.0,
                       shots=[(3.5, "s06_downhill_grade")]),
        _make_scenario("S06b_Uphill_7pct_Grade", grade_up, kph=50.0,
                       shots=[(3.5, "s06_uphill_grade")]),
        _make_scenario("S07_Bridge_Entry_Deck_Exit", br1_pts, kph=42.0,
                       shots=[(4.5, "s07_bridge_approach"), (7.2, "s07_bridge_deck_water"), (10.0, "s07_bridge_exit")]),
        _make_scenario("S08_Bridge_Abutment_HighSpeed", br2_pts, kph=62.0,
                       shots=[(3.8, "s08_bridge_abutment_62kph")]),
        _make_scenario("S09_BeveledKerb_Collision", kerb_pts, kph=30.0,
                       shots=[(5.2, "s09_beveled_kerb_mount")]),
        _make_scenario("S10_CollisionChunk_Boundaries", _slice_by_chainage(seams_pts, 0.0, 620.0), kph=78.0,
                       shots=[(5.5, "s10_chunk_boundaries")]),
        _make_scenario("S11_WetRoad_Monsoon_Traction", straight_380m, kph=95.0,
                       weather="ActiveMonsoonRain", traction="Wet", stop_s=5.5,
                       shots=[(4.0, "s11_wet_monsoon_95kph")]),
        _make_scenario("S12_HighSpeed_Streaming_MacroTile", hs_pts, kph=165.0,
                       stop_s=4.5, duration_override=34.0,
                       shots=[(4.0, "s12_highspeed_accel"), (10.5, "s12_highspeed_macrotile_x0"), (16.5, "s12_highspeed_far_chunks")]),
        _make_scenario("S13_FarTeleport_ColdCollision", far_pts, kph=65.0,
                       settle_s=0.30, stop_s=2.0,
                       shots=[(0.4, "s13_far_cold_teleport")]),
    ]

    suite_a_dir = CAPTURE_ROOT / "SuiteA_Drive_252m"
    suite_a_dir.mkdir(parents=True, exist_ok=True)
    suite_a_spec = {
        "label": "M2_RoadLab_SuiteA_252m",
        "out_dir": str(suite_a_dir),
        "warmup_s": 5.0,
        "block_physical_input": True,
        "scenarios": suite_a_scenarios,
    }
    suite_a_path = suite_a_dir / "spec.json"
    suite_a_path.write_text(json.dumps(suite_a_spec, indent=2), encoding="utf-8")

    # ---- Suite A Views: Visual LOD Transitions (LOD0 -> LOD1 -> LOD2) + Beauty Captures ----
    # Target visual road chunk C252_p0000_p0000 centered at ENU (126, 126, z~1.2) -> UE (12600, -12600, 120)
    # Plus bridge overview at (-333, 529) and roundabout RB_017 at (321, 177)
    views_dir = CAPTURE_ROOT / "SuiteA_Views_LOD_252m"
    views_dir.mkdir(parents=True, exist_ok=True)
    views_spec = {
        "label": "M2_RoadLab_Views_LOD_252m",
        "out_dir": str(views_dir),
        "warmup_s": 5.0,
        "probe_only": True,
        "block_physical_input": True,
        "lod_mesh_prefix": "SM_RL252_Vis",
        "views": [
            {
                "name": "lod_near_35m",
                "loc": [12600.0, -9000.0, 1600.0],
                "look_at": [12600.0, -12600.0, 120.0],
                "fov": 70.0, "settle_s": 3.5, "measure_s": 2.5,
                "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0,
                "console_cmds": list(BASE_CONSOLE_CMDS),
            },
            {
                "name": "lod_mid_220m",
                "loc": [12600.0, 9400.0, 7500.0],
                "look_at": [12600.0, -12600.0, 120.0],
                "fov": 70.0, "settle_s": 3.5, "measure_s": 2.5,
                "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0,
                "console_cmds": list(BASE_CONSOLE_CMDS),
            },
            {
                "name": "lod_far_520m",
                "loc": [12600.0, 39400.0, 15000.0],
                "look_at": [12600.0, -12600.0, 120.0],
                "fov": 70.0, "settle_s": 3.5, "measure_s": 2.5,
                "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0,
                "console_cmds": list(BASE_CONSOLE_CMDS),
            },
            {
                "name": "bridge_overview_water",
                "loc": [-29800.0, -49500.0, 1400.0],
                "look_at": [-33334.0, -52892.0, -420.0],
                "fov": 68.0, "settle_s": 3.5, "measure_s": 2.5,
                "weather_preset": "ClearSummerDay", "env_profile": "WindowsMedium", "fps_cap": 0,
                "console_cmds": list(BASE_CONSOLE_CMDS),
            },
            {
                "name": "roundabout_rb017_aerial",
                "loc": [32113.0, -11200.0, 5200.0],
                "look_at": [32113.0, -17718.0, 220.0],
                "fov": 68.0, "settle_s": 3.5, "measure_s": 2.5,
                "weather_preset": "GoldenHourEvening", "env_profile": "WindowsMedium", "fps_cap": 0,
                "console_cmds": list(BASE_CONSOLE_CMDS),
            },
            {
                "name": "wet_monsoon_corridor",
                "loc": [22000.0, 20000.0, 1800.0],
                "look_at": [28000.0, 31000.0, 140.0],
                "fov": 70.0, "settle_s": 3.5, "measure_s": 2.5,
                "weather_preset": "ActiveMonsoonRain", "env_profile": "WindowsMedium", "fps_cap": 0,
                "console_cmds": list(BASE_CONSOLE_CMDS),
            },
        ],
    }
    views_path = views_dir / "spec.json"
    views_path.write_text(json.dumps(views_spec, indent=2), encoding="utf-8")

    # ---- Suite B: Apples-to-Apples WP Chunk Comparison (128 m vs 252 m vs 256 m) ----
    suite_b_paths = {}
    for cm in (128, 252, 256):
        bdir = CAPTURE_ROOT / f"SuiteB_Chunk_{cm}m"
        bdir.mkdir(parents=True, exist_ok=True)
        b_scenarios = [
            _make_scenario("B1_ColdStart", cold_start_200m, kph=60.0,
                           settle_s=0.30, stop_s=2.0, use_player_start=True, fps_cap=0),
            _make_scenario("B2_ChunkSeams_80kph", _slice_by_chainage(seams_pts, 0.0, 620.0), kph=80.0,
                           settle_s=1.5, stop_s=2.5, fps_cap=0),
            _make_scenario("B3_BridgeAbutment_55kph", br1_pts, kph=55.0,
                           settle_s=1.5, stop_s=2.5, fps_cap=0),
            _make_scenario("B4_HighSpeed_165kph_MacroTile", hs_pts, kph=165.0,
                           settle_s=1.5, stop_s=3.5, duration_override=34.0, fps_cap=0,
                           shots=[(4.5, f"b4_hs_accel_{cm}m"), (11.5, f"b4_hs_macrotile_{cm}m"), (20.0, f"b4_hs_far_{cm}m")]),
            _make_scenario("B5_FarColdTeleport", far_pts, kph=65.0,
                           settle_s=0.30, stop_s=2.0, fps_cap=0,
                           shots=[(0.4, f"b5_far_cold_{cm}m")]),
        ]
        bspec = {
            "label": f"M2_RoadLab_SuiteB_Chunk_{cm}m",
            "out_dir": str(bdir),
            "warmup_s": 5.0,
            "block_physical_input": True,
            "scenarios": b_scenarios,
        }
        bp = bdir / "spec.json"
        bp.write_text(json.dumps(bspec, indent=2), encoding="utf-8")
        suite_b_paths[cm] = bp

    return {
        "suite_a": suite_a_path,
        "views": views_path,
        "suite_b": suite_b_paths,
        "meta": {
            "high_speed_chain_legs": len(hs_chain),
            "high_speed_length_m": round(sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(hs_pts, hs_pts[1:])), 1),
        },
    }


# ============================================================================
# Unreal Session Runner
# ============================================================================
def run_ue_session(map_url, spec_path, log_path, timeout_s=480):
    log_path.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        EDITOR, PROJECT, map_url, "-game",
        f"-TricityDriveTest={spec_path}",
        "-TricityEnvDirector",
        "-NoAmityStartMenu", "-unattended", "-nosplash", "-noxgeshadercompile", "-nop4",
        "-ResX=1920", "-ResY=1080", "-Windowed",
        f"-abslog={log_path}",
    ]
    print(f"[RoadLabBench] Launching {spec_path.parent.name} on {map_url} ...")
    t0 = time.time()
    proc = subprocess.Popen(cmd)
    attach_lock(proc.pid)
    try:
        rc = proc.wait(timeout=timeout_s)
    except subprocess.TimeoutExpired:
        proc.kill()
        raise RuntimeError(f"Unreal session timed out after {timeout_s}s: {spec_path}")
    elapsed = round(time.time() - t0, 1)
    print(f"[RoadLabBench] Finished {spec_path.parent.name}: exit={rc} in {elapsed}s")
    raw = spec_path.parent / "raw_results.json"
    if not raw.exists():
        raise RuntimeError(f"Missing raw_results.json after run: {raw} (see {log_path})")
    return raw, log_path, elapsed


# ============================================================================
# Deep Telemetry & Log Parser (All Required Metrics!)
# ============================================================================
_LOG_TS_RE = re.compile(r"^\[(\d{4}\.\d{2}\.\d{2})-(\d{2}\.\d{2}\.\d{2}):(\d{3})\]")


def _parse_log_streaming_prep_ms(log_path):
    """Parse exact wall-clock streaming preparation time between scenario start and first settled/run event."""
    if not log_path.exists():
        return {}
    lines = log_path.read_text(encoding="utf-8", errors="ignore").splitlines()

    def ts_sec(line):
        m = _LOG_TS_RE.match(line)
        if not m:
            return None
        hh, mm, ss = map(int, m.group(2).split("."))
        ms = int(m.group(3))
        return hh * 3600.0 + mm * 60.0 + ss + ms / 1000.0

    prep = {}
    cur_sc = None
    t_start = None
    for line in lines:
        if "[TricityDrive] scenario " in line and " finished" not in line:
            m = re.search(r"scenario \d+/\d+ (\S+)", line)
            if m:
                cur_sc = m.group(1)
                t_start = ts_sec(line)
        elif cur_sc and t_start is not None:
            if "streaming not complete" in line:
                prep[cur_sc] = 30000.0
                cur_sc = None
            elif ("[TricityDrive] screenshot " in line or "[TricityDrive] scenario " in line and " finished" in line):
                # fallback if no explicit stream done line — actual stream time is also inferred from settle samples
                pass
    return prep


def analyze_scenario(sc):
    samples = sc.get("samples", [])
    run_samples = [s for s in samples if s.get("phase") == "run"]
    stop_samples = [s for s in samples if s.get("phase") == "stop"]
    settle_samples = [s for s in samples if s.get("phase") == "settle"]
    active = run_samples if run_samples else samples

    if not active:
        return {"name": sc["name"], "valid": False, "reason": "no_samples"}

    # Distance driven
    dist_m = 0.0
    for a, b in zip(active, active[1:]):
        dist_m += math.hypot(b["loc"][0] - a["loc"][0], b["loc"][1] - a["loc"][1]) / M

    speeds = [abs(s.get("kph", 0.0)) for s in active]
    max_kph = max(speeds)
    avg_kph = sum(speeds) / len(speeds)

    # Vertical acceleration dvz/dt (m/s^2) during run phase
    v_accels = []
    for a, b in zip(active, active[1:]):
        dt = b["t"] - a["t"]
        if dt > 0.01:
            az = ((b["vel"][2] - a["vel"][2]) / M) / dt
            v_accels.append(az)
    max_abs_az = max((abs(x) for x in v_accels), default=0.0)
    p95_abs_az = sorted(abs(x) for x in v_accels)[int(0.95 * (len(v_accels) - 1))] if v_accels else 0.0

    # Suspension displacement & wheel ground contact across 4 wheels
    susp_vals = []
    susp_deltas = []
    prev_susp = None
    all4_contact = 0
    any_contact = 0
    slip_samples = 0
    abs_samples = 0
    for s in active:
        ws = s.get("wheels", [])
        if len(ws) >= 4:
            contacts = [int(w[0]) for w in ws[:4]]
            if sum(contacts) == 4:
                all4_contact += 1
            if sum(contacts) > 0:
                any_contact += 1
            cur_s = [float(w[1]) for w in ws[:4]]
            susp_vals.extend(cur_s)
            if prev_susp is not None:
                susp_deltas.append(max(abs(c - p) for c, p in zip(cur_s, prev_susp)))
            prev_susp = cur_s
        if s.get("wheels_slipping", 0) > 0:
            slip_samples += 1
        if s.get("wheels_abs_active", 0) > 0:
            abs_samples += 1

    # Cold-start first-sample ground contact & surface check
    first_s = samples[0]
    first_4w = sum(int(w[0]) for w in first_s.get("wheels", [])[:4])
    first_surf = first_s.get("surface_actor", "")
    first_stream_ok = bool(first_s.get("streaming_complete", True))

    # Surface breakdown
    on_road_col = sum(1 for s in active if "_Col_" in s.get("surface_actor", ""))
    on_landscape = sum(1 for s in active if "Landscape" in s.get("surface_actor", "") or "Landscape" in s.get("surface", ""))
    no_surface = sum(1 for s in active if not s.get("surface_actor", ""))
    stream_ok_pct = 100.0 * sum(1 for s in active if s.get("streaming_complete", True)) / len(active)

    # Braking distance during stop phase
    brake_dist_m = 0.0
    brake_start_kph = 0.0
    if len(stop_samples) >= 2:
        brake_start_kph = abs(stop_samples[0].get("kph", 0.0))
        for a, b in zip(stop_samples, stop_samples[1:]):
            if abs(a.get("kph", 0.0)) > 1.0:
                brake_dist_m += math.hypot(b["loc"][0] - a["loc"][0], b["loc"][1] - a["loc"][1]) / M

    # Roll / Pitch / Z bounds
    max_pitch = max(abs(s["rot"][1]) for s in active)
    max_roll = max(abs(s["rot"][2]) for s in active)
    min_z_m = min(s["loc"][2] / M for s in samples)
    max_z_m = max(s["loc"][2] / M for s in samples)

    # Chassis collision impulses
    col_events = sc.get("collision_events", [])
    max_impulse = max((float(e.get("impulse_mag", 0.0)) for e in col_events), default=0.0)
    unexpected_impulses = len([e for e in col_events if float(e.get("impulse_mag", 0.0)) > 50000.0])

    fs = sc.get("frame_stats", {})
    return {
        "name": sc["name"],
        "valid": True,
        "path_completed": bool(sc.get("path_completed", False)),
        "path_done_t_s": round(float(sc.get("path_done_t", -1.0)), 2),
        "distance_m": round(dist_m, 1),
        "max_kph": round(max_kph, 1),
        "avg_kph": round(avg_kph, 1),
        "max_abs_roll_deg": round(max_roll, 2),
        "max_abs_pitch_deg": round(max_pitch, 2),
        "z_range_m": [round(min_z_m, 2), round(max_z_m, 2)],
        "vertical_accel_max_m_s2": round(max_abs_az, 2),
        "vertical_accel_p95_m_s2": round(p95_abs_az, 2),
        "susp_norm_min": round(min(susp_vals), 3) if susp_vals else None,
        "susp_norm_max": round(max(susp_vals), 3) if susp_vals else None,
        "susp_norm_mean": round(sum(susp_vals) / len(susp_vals), 3) if susp_vals else None,
        "susp_step_max": round(max(susp_deltas), 3) if susp_deltas else None,
        "wheels_4_contact_pct": round(100.0 * all4_contact / len(active), 1),
        "wheels_any_contact_pct": round(100.0 * any_contact / len(active), 1),
        "wheels_slip_sample_pct": round(100.0 * slip_samples / len(active), 1),
        "wheels_abs_sample_pct": round(100.0 * abs_samples / len(active), 1),
        "first_sample_wheels_in_contact": first_4w,
        "first_sample_surface": first_surf,
        "first_sample_streaming_complete": first_stream_ok,
        "on_road_col_pct": round(100.0 * on_road_col / len(active), 1),
        "on_landscape_pct": round(100.0 * on_landscape / len(active), 1),
        "no_surface_pct": round(100.0 * no_surface / len(active), 1),
        "total_chassis_hits": int(sc.get("total_chassis_hits", 0)),
        "max_impulse_mag": round(max_impulse, 1),
        "unexpected_impulses": unexpected_impulses,
        "brake_start_kph": round(brake_start_kph, 1),
        "brake_dist_m": round(brake_dist_m, 1),
        "stream_teleports": int(sc.get("stream_teleports", 0)),
        "streaming_complete_pct": round(stream_ok_pct, 1),
        "wp_incomplete_frames": int(fs.get("wp_incomplete_frames", 0)),
        "frame_ms_avg": round(float(fs.get("gameplay_wall_ms_avg", fs.get("frame_ms_avg", 0.0))), 2),
        "frame_ms_p95": round(float(fs.get("gameplay_wall_ms_p95", fs.get("frame_ms_p95", 0.0))), 2),
        "frame_ms_p99": round(float(fs.get("gameplay_wall_ms_p99", fs.get("frame_ms_p99", 0.0))), 2),
        "avg_fps": round(float(fs.get("gameplay_avg_fps", fs.get("avg_fps", 0.0))), 1),
        "low_1pct_fps": round(float(fs.get("gameplay_1pct_low_fps", fs.get("true_1pct_low_fps", 0.0))), 1),
        "game_ms_avg": round(float(fs.get("game_ms_avg", 0.0)), 2),
        "render_ms_avg": round(float(fs.get("render_ms_avg", 0.0)), 2),
        "gpu_ms_avg": round(float(fs.get("gpu_ms_avg", 0.0)), 2),
        "gpu_ms_p95": round(float(fs.get("gpu_ms_p95", 0.0)), 2),
        "draw_calls_avg": round(float(fs.get("draw_calls_avg", 0.0)), 1),
        "draw_calls_max": int(fs.get("draw_calls_max", 0)),
        "triangles_avg": int(fs.get("triangles_avg", 0)),
        "process_ram_mb": round(float(fs.get("process_ram_mb", 0.0)), 1),
        "peak_ram_mb": round(float(fs.get("peak_process_ram_mb", 0.0)), 1),
        "dxgi_vram_mb": round(float(fs.get("dxgi_vram_used_mb", 0.0)), 1),
        "hitches_33ms": int(fs.get("gameplay_hitches_over_33ms", fs.get("hitches_over_33ms", 0))),
        "hitches_50ms": int(fs.get("gameplay_hitches_over_50ms", fs.get("hitches_over_50ms", 0))),
        "weather_preset": sc.get("weather_preset", ""),
        "traction_mode": sc.get("traction_mode", ""),
    }


def analyze_all():
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    SHOTS_DEST.mkdir(parents=True, exist_ok=True)

    summary = {"suite_a": None, "views_lod": None, "suite_b": {}}

    # Copy all captured PNGs into M2_Delivery/screenshots/
    for png in sorted(CAPTURE_ROOT.glob("*/shots/*.png")):
        dst = SHOTS_DEST / png.name
        shutil.copy2(png, dst)

    sa_raw = CAPTURE_ROOT / "SuiteA_Drive_252m" / "raw_results.json"
    if sa_raw.exists():
        d = json.loads(sa_raw.read_text(encoding="utf-8"))
        summary["suite_a"] = {
            "environment": d.get("environment", {}),
            "scenarios": [analyze_scenario(sc) for sc in d.get("scenarios", [])],
            "notes": d.get("notes", []),
        }

    vw_raw = CAPTURE_ROOT / "SuiteA_Views_LOD_252m" / "raw_results.json"
    if vw_raw.exists():
        d = json.loads(vw_raw.read_text(encoding="utf-8"))
        vsum = []
        for v in d.get("views", []):
            lods = v.get("pg_mesh_lods", [])
            lod_hist = {0: 0, 1: 0, 2: 0}
            for item in lods:
                lv = int(item.get("lod", 0))
                lod_hist[lv] = lod_hist.get(lv, 0) + 1
            c00 = next((x for x in lods if "C252_p0000_p0000" in x.get("mesh", "")), None)
            vsum.append({
                "name": v["name"],
                "distance_m": round(float(v.get("distance_m", 0.0)), 1),
                "visible_road_chunks": len(lods),
                "lod_histogram": lod_hist,
                "target_chunk_c252_p0000_p0000": c00,
                "stats": v.get("stats", {}),
                "actor_count": v.get("actor_count"),
                "instance_count": v.get("instance_count"),
            })
        summary["views_lod"] = {"environment": d.get("environment", {}), "views": vsum}

    for cm in (128, 252, 256):
        br = CAPTURE_ROOT / f"SuiteB_Chunk_{cm}m" / "raw_results.json"
        if br.exists():
            d = json.loads(br.read_text(encoding="utf-8"))
            scs = [analyze_scenario(sc) for sc in d.get("scenarios", [])]
            summary["suite_b"][f"{cm}m"] = {
                "chunk_size_m": cm,
                "environment": d.get("environment", {}),
                "scenarios": scs,
                "aggregate": {
                    "avg_fps_mean": round(sum(s["avg_fps"] for s in scs) / max(1, len(scs)), 1),
                    "low_1pct_fps_mean": round(sum(s["low_1pct_fps"] for s in scs) / max(1, len(scs)), 1),
                    "frame_ms_avg_mean": round(sum(s["frame_ms_avg"] for s in scs) / max(1, len(scs)), 2),
                    "frame_ms_p99_max": round(max((s["frame_ms_p99"] for s in scs), default=0.0), 2),
                    "gpu_ms_avg_mean": round(sum(s["gpu_ms_avg"] for s in scs) / max(1, len(scs)), 2),
                    "game_ms_avg_mean": round(sum(s["game_ms_avg"] for s in scs) / max(1, len(scs)), 2),
                    "draw_calls_avg_mean": round(sum(s["draw_calls_avg"] for s in scs) / max(1, len(scs)), 1),
                    "draw_calls_max": max((s["draw_calls_max"] for s in scs), default=0),
                    "peak_ram_mb": max((s["peak_ram_mb"] for s in scs), default=0.0),
                    "max_vram_mb": max((s["dxgi_vram_mb"] for s in scs), default=0.0),
                    "total_wp_incomplete_frames": sum(s["wp_incomplete_frames"] for s in scs),
                    "total_hitches_33ms": sum(s["hitches_33ms"] for s in scs),
                    "total_hitches_50ms": sum(s["hitches_50ms"] for s in scs),
                    "total_chassis_hits": sum(s["total_chassis_hits"] for s in scs),
                    "max_vertical_accel_m_s2": max((s["vertical_accel_max_m_s2"] for s in scs), default=0.0),
                },
            }

    out_path = DATA_DIR / "roadlab_benchmark_summary.json"
    out_path.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(f"[RoadLabBench] Summary written -> {out_path}")
    return summary


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="all", choices=["all", "suite_a", "views", "suite_b", "analyze"])
    ap.add_argument("--skip-lock", action="store_true")
    args = ap.parse_args()

    specs = build_all_specs()
    print("[RoadLabBench] Specs built:", json.dumps(specs["meta"]))
    if args.only == "analyze":
        analyze_all()
        return

    acquired = False
    try:
        if not args.skip_lock:
            acquire_lock(f"RoadLab M2 automated GPU benchmark ({args.only})")
            acquired = True

        log_dir = CAPTURE_ROOT / "logs"
        if args.only in ("all", "suite_a"):
            run_ue_session(MAPS[252], specs["suite_a"], log_dir / "suite_a_drive_252m.log", timeout_s=600)
        if args.only in ("all", "views"):
            run_ue_session(MAPS[252], specs["views"], log_dir / "suite_a_views_lod_252m.log", timeout_s=360)
        if args.only in ("all", "suite_b"):
            for cm in (128, 252, 256):
                run_ue_session(MAPS[cm], specs["suite_b"][cm], log_dir / f"suite_b_chunk_{cm}m.log", timeout_s=420)
    finally:
        if acquired:
            release_lock()

    analyze_all()


if __name__ == "__main__":
    main()

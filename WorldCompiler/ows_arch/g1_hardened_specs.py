r"""G1 Hardened Runtime Validation Specs Generator (PG_Streaming_V4 — Approved 12-Test + 6-Stage Benchmark Suite).
Reads registry/portals/EXP_PG_001.json and generates deterministic specs (zero C++ or map modifications required):
  - spec_views.json             : street reference views (small exterior + road + real persistent Chaos vehicle)
  - spec_visual_parallax.json   : all 4 mapped windows live street proof, strafe/crouch/approach parallax, live Chaos car, HDR A/B
  - spec_edge_cases.json        : cold async load, vehicle rejection, interrupted load, missing portal, blocked exit, 10 rapid cycles, disconnect cleanup, full unload
  - spec_benchmark_6stage.json  : 6 benchmarks (Exterior Only, Interior 0 Win, 1 Win, 2 Win, 4 Win, Post-Unload) with profilegpu
  - spec_continuous_demo.json   : one unbroken continuous gameplay sequence for the final MP4 recording

Usage:
  C:\Python313\python.exe g1_hardened_specs.py <run_dir>
"""
import json
import math
import os
import sys

REG = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "design", "EvolvableOpenWorld", "registry")
run = sys.argv[1]
os.makedirs(run, exist_ok=True)
r = json.load(open(os.path.join(REG, "portals", "EXP_PG_001.json")))

ent_ext = next(e for e in r["entrances"] if e["id"].endswith("ENT_EXT"))
ex, ey, ez = ent_ext["world_ue_cm"]
ext_yaw = ent_ext["yaw_ue"]                      # pointing INTO exterior doorway
out_yaw = (ext_yaw + 180.0) % 360.0              # pointing OUT onto street
fx, fy = math.cos(math.radians(ext_yaw)), math.sin(math.radians(ext_yaw))  # unit vector INTO exterior door
sx, sy = -fy, fx                                 # along-street horizontal vector

rx_m, ry_m = r["reserved_interior_location_enu_m"]
ix0, iy0 = rx_m * 100.0, -ry_m * 100.0          # interior local (0, 0) in UE cm (UE +X = +a, UE -Y = +b)

start_outside_close = [round(ex - fx * 640.0, 1), round(ey - fy * 640.0, 1), 110.0]
start_far_unloaded = [round(ex - fx * 1400.0 + sx * 9200.0, 1), round(ey - fy * 1400.0 + sy * 9200.0, 1), 150.0]
start_preload_edge = [round(ex - fx * 1200.0 + sx * 1200.0, 1), round(ey - fy * 1200.0 + sy * 1200.0, 1), 150.0]
ps_loc = r.get("player_start_ue_cm", [ex - fx * 500.0, ey - fy * 500.0, 120.0])

# Standardized interior positions (UE cm)
int_hall_entry = [round(ix0 + 350.0, 1), round(iy0, 1), 100.0]
int_win_far = [round(ix0 + 1350.0, 1), round(iy0, 1), 100.0]       # 6.5 m back from WIN_001
int_win_mid = [round(ix0 + 1660.0, 1), round(iy0, 1), 100.0]       # 3.4 m back from WIN_001
int_win_close = [round(ix0 + 1820.0, 1), round(iy0, 1), 100.0]     # 1.8 m back from WIN_001
int_win_parallax = [round(ix0 + 1740.0, 1), round(iy0, 1), 100.0]  # 2.6 m back: window stays 100% in frame during strafe & crouch!
int_bench_4win = [round(ix0 + 1150.0, 1), round(iy0 - 140.0, 1), 100.0]   # b = +1.4 m, 8.5 m back -> sees all 4 windows WIN_001..004!
int_bench_2win = [round(ix0 + 1650.0, 1), round(iy0 + 210.0, 1), 100.0]   # b = -2.1 m, 3.5 m back -> sees WIN_002 & WIN_001 only (WIN_003/004 culled off-screen!)
int_before_exit = [round(ix0 + 150.0, 1), round(iy0, 1), 100.0]

common = {"warmup_s": 8.0, "block_physical_input": True}

# ------------------------------------------------------------------ 1. Street Views
wx, wy, wz = r["windows"][0]["exterior_anchor_ue"]["loc"]
wyaw = r["windows"][0]["exterior_anchor_ue"]["yaw"]
ox, oy = math.cos(math.radians(wyaw)), math.sin(math.radians(wyaw))
views = [
    {"name": "G1_street_exterior_and_traffic", "loc": [wx + ox * 1750 + oy * 550, wy + oy * 1750 - ox * 550, 240.0],
     "look_at": [wx, wy, wz - 40], "fov": 70.0, "settle_s": 5.0, "measure_s": 2.0},
    {"name": "G1_street_wide_context", "loc": [wx + ox * 2800 - oy * 900, wy + oy * 2800 + ox * 900, 620.0],
     "look_at": [wx, wy, 200.0], "fov": 75.0, "settle_s": 3.0, "measure_s": 2.0},
]
json.dump(
    dict(common, label="g1_views", out_dir=run.replace("\\", "/") + "/views", probe_only=True, views=views, scenarios=[]),
    open(os.path.join(run, "spec_views.json"), "w"),
    indent=1,
)

# ------------------------------------------------------------------ 2. Visual, All-4-Windows, Parallax (Strafe/Crouch/Approach), Live Car & HDR
visual_sc = {
    "name": "G1_visual_all4_parallax_hdr",
    "use_player_start": False,
    "start": start_outside_close,
    "yaw": round(ext_yaw, 2),
    "settle_s": 3.0,
    "duration_s": 48.0,
    "stop_s": 0.5,
    "fps_cap": 0,
    "hide_hud": False,
    "disable_screen_messages": True,
    "console_cmds": ["tricity.Portal.DebugHud 1", "tricity.Portal.DisableAllWindows 0", "tricity.Portal.EnableBenchmarkWindows 0"],
    "keys": [
        # Walk straight into exterior doorway (6.4 m at ~5 m/s -> 1.8 s reaches doorway & enters interior atrium!)
        {"key": "W", "t0": 1.0, "t1": 3.0},
        # Walk from atrium toward WIN_001 (far -> mid -> close)
        {"key": "W", "t0": 6.5, "t1": 8.6},
        {"key": "W", "t0": 9.8, "t1": 10.6},
        {"key": "W", "t0": 11.8, "t1": 12.3},
        # Controlled lateral strafe (+/- 0.85 m so WIN_001 remains 100% framed while foreground/background parallax shifts clearly!)
        {"key": "D", "t0": 15.0, "t1": 15.22},
        {"key": "A", "t0": 16.5, "t1": 16.96},
        {"key": "D", "t0": 18.2, "t1": 18.43},
        # Return walk straight out through ENT_INT -> ENT_EXT at end
        {"key": "W", "t0": 44.0, "t1": 47.0},
    ],
    "events": [
        {"t": 0.2, "type": "cam_boom:220,0,58,18"},
        {"t": 0.3, "type": "cam_rot:%.1f,-4.0" % ext_yaw},
        # Inside massive 3-floor atrium (t=3.5..6.2): pan to showcase 3-storey balconies, columns & vast scale
        {"t": 3.4, "type": "cam_rot:-38.0,16.0,1.2"},
        {"t": 5.2, "type": "cam_rot:0.0,-2.0,1.0"},
        # Exact parallax calibration pose at 2.6 m back from WIN_001 before strafe & crouch
        {"t": 14.0, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (int_win_parallax[0], int_win_parallax[1], int_win_parallax[2])},
        {"t": 14.1, "type": "cam_rot:0.0,-2.0"},
        # Crouch parallax at 2.6 m back (standing ref at 19.2 -> crouched at 19.6 -> uncrouched at 22.0)
        {"t": 19.6, "type": "crouch_on"},
        {"t": 22.0, "type": "crouch_off"},
        # Move close (1.8 m) in TRUE FIRST-PERSON perspective (0 cm boom at eye level!) + +/-30 deg ANGLED perspective checks!
        {"t": 22.8, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (int_win_close[0], int_win_close[1], int_win_close[2])},
        {"t": 22.9, "type": "cam_boom:0,0,0,58"},
        {"t": 23.0, "type": "cam_rot:0.0,-2.0"},
        # Angled perspective left (+30 deg yaw looking right through window from b = -1.35 m) & right (-30 deg yaw from b = +1.35 m)
        {"t": 28.0, "type": "portal_teleport:%.1f,%.1f,%.1f,28.0" % (ix0 + 1780.0, iy0 + 135.0, 100.0)},
        {"t": 28.1, "type": "cam_rot:28.0,-2.0"},
        {"t": 29.6, "type": "portal_teleport:%.1f,%.1f,%.1f,-28.0" % (ix0 + 1780.0, iy0 - 135.0, 100.0)},
        {"t": 29.7, "type": "cam_rot:-28.0,-2.0"},
        # Restore center first-person for HDR A/B verification (Mode 1 = raw SCS_SceneColorHDR vs Mode 0 = SCS_FinalColorHDR + EyeAdaptationInverse)
        {"t": 31.2, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (int_win_close[0], int_win_close[1], int_win_close[2])},
        {"t": 31.3, "type": "cam_rot:0.0,-2.0"},
        {"t": 31.4, "type": "console:tricity.Portal.CaptureSourceMode 1"},
        {"t": 33.0, "type": "console:tricity.Portal.CaptureSourceMode 0"},
        # Test 1: Enable ALL FOUR mapped windows (WIN_001..WIN_004) and inspect all four rendering actual exterior street!
        {"t": 34.4, "type": "cam_boom:220,0,58,18"},
        {"t": 34.5, "type": "console:tricity.Portal.EnableBenchmarkWindows 1"},
        {"t": 34.6, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (int_bench_4win[0], int_bench_4win[1], int_bench_4win[2])},
        {"t": 34.7, "type": "cam_rot:0.0,-2.0"},
        # Close inspection of WIN_002 + WIN_001 (left pair)
        {"t": 37.2, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (int_bench_2win[0], int_bench_2win[1], int_bench_2win[2])},
        {"t": 37.3, "type": "cam_rot:0.0,-2.0"},
        # Close inspection of WIN_003 + WIN_004 (right pair, at b = +4.2 m)
        {"t": 39.8, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (ix0 + 1650.0, iy0 - 420.0, 100.0)},
        {"t": 39.9, "type": "cam_rot:0.0,-2.0"},
        # Disable benchmark windows and walk out via return portal ENT_INT -> ENT_EXT
        {"t": 42.4, "type": "console:tricity.Portal.EnableBenchmarkWindows 0"},
        {"t": 43.0, "type": "portal_teleport:%.1f,%.1f,%.1f,180.0" % (int_before_exit[0], int_before_exit[1], int_before_exit[2])},
        {"t": 43.2, "type": "cam_rot:180.0,-3.0"},
    ],
    "shots": [
        {"t": 0.6, "name": "01_exterior_small_house"},
        {"t": 4.8, "name": "02_interior_massive_atrium"},
        {"t": 9.2, "name": "03_window_approach_far"},
        {"t": 11.2, "name": "04_window_approach_mid"},
        {"t": 13.0, "name": "05_window_approach_close"},
        {"t": 15.9, "name": "06_window_strafe_right_parallax"},
        {"t": 17.6, "name": "07_window_strafe_left_parallax"},
        {"t": 19.2, "name": "08_window_standing_ref"},
        {"t": 21.1, "name": "09_window_crouched_parallax"},
        {"t": 24.0, "name": "10_first_person_live_vehicle_t1"},
        {"t": 25.8, "name": "11_first_person_live_vehicle_t2"},
        {"t": 27.3, "name": "12_first_person_live_vehicle_t3"},
        {"t": 29.0, "name": "13_angled_perspective_plus28deg"},
        {"t": 30.6, "name": "14_angled_perspective_minus28deg"},
        {"t": 32.4, "name": "15_hdr_raw_scenecolor_mode1"},
        {"t": 33.9, "name": "16_hdr_finalcolor_single_tonemap_mode0"},
        {"t": 36.4, "name": "17_all_4_windows_live_street"},
        {"t": 39.0, "name": "18_windows_002_and_001_closeup"},
        {"t": 41.6, "name": "19_windows_003_and_004_closeup"},
        {"t": 47.4, "name": "20_exited_original_position"},
    ],
}
json.dump(
    dict(common, label="g1_visual_parallax", out_dir=run.replace("\\", "/") + "/visual_parallax", scenarios=[visual_sc]),
    open(os.path.join(run, "spec_visual_parallax.json"), "w"),
    indent=1,
)

# ------------------------------------------------------------------ 3. Edge Cases, 10+ Cycles, Vehicle Rejection, Disconnection & Full Unload
sc_cold_veh_int = {
    "name": "G1_edge_cold_vehicle_interrupt",
    "use_player_start": False,
    "start": start_far_unloaded,
    "yaw": round(ext_yaw, 2),
    "settle_s": 2.5,
    "duration_s": 44.0,
    "stop_s": 0.5,
    "fps_cap": 0,
    "hide_hud": False,
    "disable_screen_messages": True,
    "console_cmds": ["tricity.Portal.DebugHud 1"],
    "keys": [
        {"key": "W", "t0": 6.8, "t1": 10.2},
    ],
    "events": [
        # Start 92 m away (Unloaded) -> jump beside parked car -> enter car -> overlap ENT_EXT with SportsCar_Pawn (Test 10: Vehicle rejection!)
        {"t": 3.2, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ps_loc[0], ps_loc[1] + 150.0, 120.0, ext_yaw)},
        {"t": 4.2, "type": "portal_enter_car"},
        {"t": 5.8, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ex, ey, 60.0, ext_yaw)},
        # Park car back out of doorway, exit car, jump 92 m away and wait for Unloaded
        {"t": 10.8, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ps_loc[0], ps_loc[1], 60.0, ext_yaw)},
        {"t": 11.6, "type": "portal_exit_car"},
        {"t": 12.6, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_far_unloaded[0], start_far_unloaded[1], start_far_unloaded[2], ext_yaw)},
        # Interrupted loading test: jump into preload edge -> immediately cancel mid-load -> jump back to 92 m -> verify Unloaded!
        {"t": 25.5, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_preload_edge[0], start_preload_edge[1], start_preload_edge[2], ext_yaw)},
        {"t": 25.65, "type": "portal_interrupt_load:EXP_PG_001"},
        {"t": 25.75, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_far_unloaded[0], start_far_unloaded[1], start_far_unloaded[2], ext_yaw)},
        # Re-approach to doorway -> verify clean cold async load to Ready!
        {"t": 31.5, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_outside_close[0], start_outside_close[1], start_outside_close[2], ext_yaw)},
    ],
    "shots": [
        {"t": 8.0, "name": "edge_01_vehicle_rejected_at_portal"},
        {"t": 38.0, "name": "edge_02_ready_after_interrupt_recovery"},
    ],
}

# Build 10 complete rapid entry/exit round-trips (20 portal transfers!) + missing pair + blocked exit + disconnect + full unload
fault_events = [
    # 1) Missing destination portal (Test 11)
    {"t": 1.0, "type": "portal_set_pair:EXP_PG_001/ENT_EXT,EXP_PG_001/NONEXISTENT"},
    {"t": 1.5, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ex, ey, 110.0, ext_yaw)},
    {"t": 2.6, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_outside_close[0], start_outside_close[1], 110.0, ext_yaw)},
    {"t": 2.9, "type": "portal_restore_pair:EXP_PG_001/ENT_EXT"},

    # 2) Valid entry + Blocked exit test (Tests 5 & 11)
    {"t": 3.6, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ex, ey, 110.0, ext_yaw)},
    {"t": 4.4, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (int_hall_entry[0], int_hall_entry[1], 100.0)},
    {"t": 5.2, "type": "portal_block_exit:EXP_PG_001/ENT_EXT"},
    {"t": 5.7, "type": "portal_teleport:%.1f,%.1f,%.1f,180.0" % (ix0 - 140.0, iy0, 110.0)},
    {"t": 7.0, "type": "portal_teleport:%.1f,%.1f,%.1f,180.0" % (int_hall_entry[0], int_hall_entry[1], 100.0)},
    {"t": 7.4, "type": "portal_unblock_exit:EXP_PG_001/ENT_EXT"},
    {"t": 8.0, "type": "portal_teleport:%.1f,%.1f,%.1f,180.0" % (ix0 - 140.0, iy0, 110.0)},
    {"t": 8.8, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_outside_close[0], start_outside_close[1], 110.0, ext_yaw)},
]

# 3) 10 complete rapid entry/exit cycles (Test 9: >= 10 cycles = 20+ additional transfers!)
t_cur = 9.6
for cyc in range(10):
    fault_events.extend([
        {"t": round(t_cur, 2), "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ex, ey, 110.0, ext_yaw)},
        {"t": round(t_cur + 0.55, 2), "type": "portal_teleport:%.1f,%.1f,%.1f,180.0" % (int_hall_entry[0], int_hall_entry[1], 100.0)},
        {"t": round(t_cur + 1.10, 2), "type": "portal_teleport:%.1f,%.1f,%.1f,180.0" % (ix0 - 140.0, iy0, 110.0)},
        {"t": round(t_cur + 1.65, 2), "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_outside_close[0], start_outside_close[1], 110.0, ext_yaw)},
    ])
    t_cur += 2.25

# 4) Final entry -> activate window & occupant exterior retention -> simulate player disconnect -> move 92 m outside -> full unload (Tests 7 & 8)
t_disc_enter = round(t_cur + 0.8, 2)
fault_events.extend([
    {"t": t_disc_enter, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ex, ey, 110.0, ext_yaw)},
    {"t": round(t_disc_enter + 1.0, 2), "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (int_win_mid[0], int_win_mid[1], 100.0)},
    {"t": round(t_disc_enter + 3.6, 2), "type": "portal_sim_disconnect:EXP_PG_001"},
    {"t": round(t_disc_enter + 4.4, 2), "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_far_unloaded[0], start_far_unloaded[1], start_far_unloaded[2], ext_yaw)},
])
fault_dur = round(t_disc_enter + 22.0, 1)

sc_faults = {
    "name": "G1_edge_faults_10cycles_disconnect",
    "use_player_start": False,
    "start": start_outside_close,
    "yaw": round(ext_yaw, 2),
    "settle_s": 2.5,
    "duration_s": fault_dur,
    "stop_s": 0.5,
    "fps_cap": 0,
    "hide_hud": False,
    "disable_screen_messages": True,
    "console_cmds": ["tricity.Portal.DebugHud 1"],
    "keys": [],
    "events": fault_events,
    "shots": [
        {"t": 6.4, "name": "edge_03_blocked_exit_kept_inside"},
        {"t": round(t_disc_enter + 2.8, 2), "name": "edge_04_after_10cycles_retaining_exterior"},
        {"t": round(fault_dur - 1.5, 2), "name": "edge_05_after_disconnect_and_full_unload"},
    ],
}
json.dump(
    dict(common, label="g1_edge_cases", out_dir=run.replace("\\", "/") + "/edge_cases", scenarios=[sc_cold_veh_int, sc_faults]),
    open(os.path.join(run, "spec_edge_cases.json"), "w"),
    indent=1,
)

# ------------------------------------------------------------------ 4. 6-Stage Benchmark Suite
# 1) Exterior Only (Unloaded)
# 2) Expanded Interior — 0 Active Windows
# 3) Expanded Interior — 1 Active Window (30 Hz + 60 Hz)
# 4) Expanded Interior — 2 Active Windows (30 Hz + 60 Hz; frustum-culled WIN_001+WIN_002 active, WIN_003+WIN_004 off-screen)
# 5) Expanded Interior — 4 Active Windows (30 Hz + 60 Hz; all 4 windows in frustum)
# 6) Post-Unload Exterior (exited + >70 m + 10 s delay -> State=Unloaded, 0 exterior retention requests)

def make_int_bench(name, pose, disable_all, enable_bench, hz, shot_name):
    return {
        "name": name,
        "use_player_start": False,
        "start": start_outside_close,
        "yaw": round(ext_yaw, 2),
        "settle_s": 2.5,
        "duration_s": 14.0,
        "stop_s": 0.2,
        "fps_cap": 0,
        "hide_hud": False,
        "disable_screen_messages": True,
        "profile_gpu_at_t": 9.0,
        "console_cmds": [
            "r.ProfileGPU.ShowUI 0",
            "tricity.Portal.DebugHud 1",
            "tricity.Portal.DisableAllWindows %d" % disable_all,
            "tricity.Portal.EnableBenchmarkWindows %d" % enable_bench,
            "tricity.Portal.UpdateHzOverride %d" % hz,
        ],
        "keys": [],
        "events": [
            {"t": 0.4, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (ex, ey, 110.0, ext_yaw)},
            {"t": 1.4, "type": "portal_teleport:%.1f,%.1f,%.1f,0.0" % (pose[0], pose[1], pose[2])},
            {"t": 1.6, "type": "cam_boom:180,0,50,15"},
            {"t": 1.7, "type": "cam_rot:0.0,-2.0"},
        ],
        "shots": [{"t": 11.5, "name": shot_name}],
    }

bench_ext_only = {
    "name": "Bench_01_Exterior_Only",
    "use_player_start": False,
    "start": start_far_unloaded,
    "yaw": round(ext_yaw, 2),
    "settle_s": 3.0,
    "duration_s": 12.0,
    "stop_s": 0.2,
    "fps_cap": 0,
    "hide_hud": False,
    "disable_screen_messages": True,
    "profile_gpu_at_t": 7.0,
    "console_cmds": ["r.ProfileGPU.ShowUI 0", "tricity.Portal.DebugHud 1", "tricity.Portal.DisableAllWindows 0", "tricity.Portal.EnableBenchmarkWindows 0"],
    "keys": [],
    "events": [{"t": 0.2, "type": "cam_rot:%.1f,-4.0" % ext_yaw}],
    "shots": [{"t": 9.5, "name": "bench_01_exterior_only"}],
}

# Post-unload stage: exit portal cleanly -> teleport to exact same start_far_unloaded -> wait 14s for full Unload -> measure 12s steady state!
# Note: in UTricityDriveTestSubsystem, we run an unload transition scenario then measure steady-state post-unload cleanly!
bench_unload_transition = {
    "name": "Bench_06a_Exit_And_Trigger_Unload",
    "use_player_start": False,
    "start": int_before_exit,
    "yaw": 180.0,
    "settle_s": 1.0,
    "duration_s": 18.0,
    "stop_s": 0.2,
    "fps_cap": 0,
    "hide_hud": False,
    "disable_screen_messages": True,
    "console_cmds": ["tricity.Portal.DebugHud 1", "tricity.Portal.DisableAllWindows 0", "tricity.Portal.EnableBenchmarkWindows 0"],
    "keys": [],
    "events": [
        # Step through return portal ENT_INT -> ENT_EXT to cleanly release authoritative occupancy + exterior streaming!
        {"t": 0.5, "type": "portal_teleport:%.1f,%.1f,%.1f,180.0" % (ix0 - 140.0, iy0, 110.0)},
        # Jump to 92 m outside so 10 s unload timer runs and completes Unloaded before Bench_06 starts!
        {"t": 1.5, "type": "portal_teleport:%.1f,%.1f,%.1f,%.1f" % (start_far_unloaded[0], start_far_unloaded[1], start_far_unloaded[2], ext_yaw)},
    ],
    "shots": [],
}

bench_post_unload = {
    "name": "Bench_06_Post_Complete_Unload",
    "use_player_start": False,
    "start": start_far_unloaded,
    "yaw": round(ext_yaw, 2),
    "settle_s": 2.0,
    "duration_s": 12.0,
    "stop_s": 0.2,
    "fps_cap": 0,
    "hide_hud": False,
    "disable_screen_messages": True,
    "profile_gpu_at_t": 7.0,
    "console_cmds": ["r.ProfileGPU.ShowUI 0", "tricity.Portal.DebugHud 1", "tricity.Portal.DisableAllWindows 0", "tricity.Portal.EnableBenchmarkWindows 0"],
    "keys": [],
    "events": [{"t": 0.2, "type": "cam_rot:%.1f,-4.0" % ext_yaw}],
    "shots": [{"t": 9.5, "name": "bench_06_post_complete_unload"}],
}

bench_scenarios = [
    bench_ext_only,
    make_int_bench("Bench_02_Interior_0_Windows", int_bench_4win, 1, 0, 60, "bench_02_0_windows"),
    make_int_bench("Bench_03_Interior_1_Window_30Hz", int_bench_4win, 0, 0, 30, "bench_03_1_window_30hz"),
    make_int_bench("Bench_03b_Interior_1_Window_60Hz", int_bench_4win, 0, 0, 60, "bench_03b_1_window_60hz"),
    make_int_bench("Bench_04_Interior_2_Windows_30Hz", int_bench_2win, 0, 1, 30, "bench_04_2_windows_30hz"),
    make_int_bench("Bench_04b_Interior_2_Windows_60Hz", int_bench_2win, 0, 1, 60, "bench_04b_2_windows_60hz"),
    make_int_bench("Bench_05_Interior_4_Windows_30Hz", int_bench_4win, 0, 1, 30, "bench_05_4_windows_30hz"),
    make_int_bench("Bench_05b_Interior_4_Windows_60Hz", int_bench_4win, 0, 1, 60, "bench_05b_4_windows_60hz"),
    bench_unload_transition,
    bench_post_unload,
]

json.dump(
    dict(common, label="g1_benchmark_6stage", out_dir=run.replace("\\", "/") + "/benchmark_6stage", scenarios=bench_scenarios),
    open(os.path.join(run, "spec_benchmark_6stage.json"), "w"),
    indent=1,
)

# ------------------------------------------------------------------ 5. Continuous Gameplay Recording (ONE unbroken take!)
# Small exterior -> Enter portal -> Explore massive 3-floor interior -> Look through mapped window (approach, strafe, crouch)
# -> Observe actual moving Chaos SportsCar_Pawn -> Exit at original geographical position -> Walk >75 m away -> Interior unloads!
demo_start = [round(ex - fx * 1100.0, 1), round(ey - fy * 1100.0, 1), 110.0]
demo_fps = 12
demo_dur = 70.0
demo_video_shots = [
    {"t": round(i / float(demo_fps), 4), "name": f"v_{i:04d}"}
    for i in range(int(demo_dur * demo_fps) + 1)
]
continuous_demo = {
    "name": "G1_continuous_gameplay_demo",
    "use_player_start": False,
    "start": demo_start,
    "yaw": round(ext_yaw, 2),
    "settle_s": 2.0,
    "duration_s": demo_dur,
    "stop_s": 0.5,
    "fps_cap": 0,
    "hide_hud": False,
    "disable_screen_messages": True,
    "console_cmds": [
        "tricity.Portal.DebugHud 1",
        "tricity.Portal.DisableAllWindows 0",
        "tricity.Portal.EnableBenchmarkWindows 1",
        "tricity.Portal.UpdateHzOverride 60",
    ],
    "keys": [
        # Phase 1 (t=2.2..4.9): Walk 11 m from sunny street through small exterior doorway -> portal enters giant 3-floor interior!
        {"key": "W", "t0": 2.2, "t1": 4.9},
        # Phase 2 (t=10.8..13.8): Walk down grand triple-height nave toward mapped window bay (~14.5 m)
        {"key": "W", "t0": 10.8, "t1": 13.8},
        # Phase 3 (t=15.0..29.5): Approach close to WIN_001 (~2.6 m), symmetric strafe right/left/center, crouch/stand, watch real Chaos car pass!
        {"key": "W", "t0": 15.0, "t1": 15.7},
        {"key": "D", "t0": 16.8, "t1": 17.05},
        {"key": "A", "t0": 18.3, "t1": 18.80},
        {"key": "D", "t0": 20.0, "t1": 20.25},
        # Phase 4 (t=31.6..36.6): Turn 180 deg and walk 24 m straight through exit vestibule ENT_INT -> back onto sunny street at ENT_EXT!
        {"key": "W", "t0": 31.6, "t1": 36.6},
        # Phase 5 (t=38.8..55.5): Walk >80 m down street away from small house -> trigger 10 s unload timer -> State: Unloaded!
        {"key": "W", "t0": 38.8, "t1": 55.5},
    ],
    "events": [
        {"t": 0.1, "type": "cam_boom:220,0,58,18"},
        {"t": 0.2, "type": "cam_rot:%.1f,-4.0" % ext_yaw},
        {"t": 0.6, "type": "cam_rot:%.1f,-3.0,0.8" % (ext_yaw + 14.0)},
        {"t": 1.5, "type": "cam_rot:%.1f,-3.0,0.5" % ext_yaw},
        # Inside massive 3-floor interior atrium (t=5.4..10.5): smooth scenic pan left -> 3-storey balconies -> right -> center at windows!
        {"t": 5.4, "type": "cam_rot:-55.0,18.0,1.6"},
        {"t": 7.3, "type": "cam_rot:52.0,16.0,2.0"},
        {"t": 9.5, "type": "cam_rot:0.0,-2.0,1.0"},
        # Crouch & stand right in front of WIN_001 while real persistent Chaos SportsCar_Pawn drives past on the street!
        {"t": 21.5, "type": "crouch_on"},
        {"t": 23.8, "type": "crouch_off"},
        # Hold 23.8..29.6 watching live moving Chaos SportsCar_Pawn cross directly through the mapped windows!
        # Smooth 180 deg turn back toward exit portal (Y=519.7 centered)
        {"t": 29.8, "type": "cam_rot:180.0,-3.0,1.4"},
        # After exiting onto sunny street at original geographical position (~t=35.9), face away along road and walk >80 m
        {"t": 37.2, "type": "cam_rot:%.1f,-4.0,1.0" % out_yaw},
        # After walking >80 m away, turn around to view small exterior house as interior finishes unloading to Unloaded!
        {"t": 55.8, "type": "cam_rot:%.1f,-3.0,1.2" % ext_yaw},
    ],
    "shots": demo_video_shots,
}
json.dump(
    dict(common, label="g1_continuous_demo", out_dir=run.replace("\\", "/") + "/continuous_demo", scenarios=[continuous_demo]),
    open(os.path.join(run, "spec_continuous_demo.json"), "w"),
    indent=1,
)

print("Generated G1 12-test + 6-stage benchmark specs in:", run)

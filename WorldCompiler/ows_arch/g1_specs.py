"""G1 runtime specs from the portal registry (registry/portals/EXP_PG_001.json). Offline; writes JSON only.
  python g1_specs.py <run_dir>
spec_walk.json: one continuous on-foot scenario - outside -> door -> portal -> expanded interior hall -> mapped window -> strafe right/left
(parallax) -> walk back -> portal -> outside. spec_views.json: street views of the parked car and the moving traffic car.
"""
import json
import math
import os
import sys

REG = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "design", "EvolvableOpenWorld", "registry")
run = sys.argv[1]
os.makedirs(run, exist_ok=True)
r = json.load(open(os.path.join(REG, "portals", "EXP_PG_001.json")))
ent = next(e for e in r["entrances"] if e["id"].endswith("ENT_EXT"))
ex, ey, ez = ent["world_ue_cm"]
yaw = ent["yaw_ue"]
fx, fy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
start = [round(ex - fx * 640.0, 1), round(ey - fy * 640.0, 1), 150.0]
walk = {"name": "G1_walk_in_window_out", "use_player_start": False, "start": start, "yaw": round(yaw, 2), "settle_s": 4.0,
        "duration_s": 34.0, "stop_s": 1.0, "fps_cap": 0, "hide_hud": False,
        "keys": [{"key": "W", "t0": 1.0, "t1": 9.5}, {"key": "D", "t0": 11.0, "t1": 12.2}, {"key": "A", "t0": 13.5, "t1": 15.9},
                 {"key": "S", "t0": 18.0, "t1": 30.0}],
        "shots": [{"t": 0.6, "name": "G1_01_outside_facing_door"}, {"t": 3.2, "name": "G1_02_doorway"}, {"t": 5.0, "name": "G1_03_after_portal"},
                  {"t": 8.0, "name": "G1_04_hall_window_ahead"}, {"t": 10.5, "name": "G1_05_at_window"}, {"t": 12.6, "name": "G1_06_strafed_right"},
                  {"t": 16.2, "name": "G1_07_strafed_left"}, {"t": 17.5, "name": "G1_08_window_again"}, {"t": 24.0, "name": "G1_09_walking_back"},
                  {"t": 31.0, "name": "G1_10_after_exit"}]}
wx, wy, wz = r["windows"][0]["exterior_anchor_ue"]["loc"]
wyaw = r["windows"][0]["exterior_anchor_ue"]["yaw"]
ox, oy = math.cos(math.radians(wyaw)), math.sin(math.radians(wyaw))
views = [{"name": "G1_street_view_car_and_window", "loc": [wx + ox * 1600 + oy * 600, wy + oy * 1600 - ox * 600, 220.0], "look_at": [wx, wy, wz - 80],
          "fov": 70.0, "settle_s": 5.0, "measure_s": 2.0},
         {"name": "G1_street_view_wide", "loc": [wx + ox * 2600, wy + oy * 2600, 600.0], "look_at": [wx, wy, 200.0], "fov": 75.0, "settle_s": 3.0, "measure_s": 2.0}]
# V2 walk (V4.1 fix): run_134413 showed D 1.2 s = +528 cm but A 2.4 s = -1124 cm, so the old walk ended 596 cm left of the
# centre line and the return path hit the wall beside the 1.4 m vestibule. Balanced strafe + a centring D, then a long backwards
# walk: back through the interior vestibule portal, out of the exterior door, and ~45 s away so the interior unload policy
# (70 m + 10 s) and the release of exterior retention requests are observed in the same continuous session.
walk2 = dict(walk, name="G1_walk_v2_round_trip", duration_s=95.0,
             keys=[{"key": "W", "t0": 1.0, "t1": 9.5}, {"key": "D", "t0": 11.0, "t1": 12.2}, {"key": "A", "t0": 13.5, "t1": 15.9},
                   {"key": "D", "t0": 17.2, "t1": 18.48}, {"key": "S", "t0": 20.0, "t1": 92.0}],
             shots=[{"t": 0.6, "name": "G1v2_01_outside_parked_car"}, {"t": 3.2, "name": "G1v2_02_doorway"},
                    {"t": 5.0, "name": "G1v2_03_after_portal"}, {"t": 8.0, "name": "G1v2_04_hall_window_ahead"},
                    {"t": 10.5, "name": "G1v2_05_at_window"}, {"t": 12.6, "name": "G1v2_06_strafed_right"},
                    {"t": 16.2, "name": "G1v2_07_strafed_left"}, {"t": 19.0, "name": "G1v2_08_centred"},
                    {"t": 26.0, "name": "G1v2_09_walking_back"}, {"t": 34.0, "name": "G1v2_10_after_exit"},
                    {"t": 55.0, "name": "G1v2_11_away"}, {"t": 90.0, "name": "G1v2_12_far_away"}])
# V3 walk: v2 proved the strafe sequence re-centres (+20 cm). From 10.5 m the window only shows sky/rooftops (rays climb above
# the parked car), so after re-centring walk ~7.5 m closer (~3 m from the window) for the close-up, then walk back out.
walk3 = dict(walk2, name="G1_walk_v3_round_trip", duration_s=98.0,
             keys=[{"key": "W", "t0": 1.0, "t1": 9.5}, {"key": "D", "t0": 11.0, "t1": 12.2}, {"key": "A", "t0": 13.5, "t1": 15.9},
                   {"key": "D", "t0": 17.2, "t1": 18.48}, {"key": "W", "t0": 19.5, "t1": 21.15}, {"key": "S", "t0": 23.0, "t1": 95.0}],
             shots=[{"t": 0.6, "name": "G1v3_01_outside_parked_car"}, {"t": 5.0, "name": "G1v3_03_after_portal"},
                    {"t": 10.5, "name": "G1v3_05_window_10m"}, {"t": 12.6, "name": "G1v3_06_strafed_right"},
                    {"t": 16.2, "name": "G1v3_07_strafed_left"}, {"t": 19.0, "name": "G1v3_08_centred"},
                    {"t": 21.6, "name": "G1v3_09_window_close"}, {"t": 22.5, "name": "G1v3_10_window_close_b"},
                    {"t": 30.0, "name": "G1v3_11_walking_back"}, {"t": 40.0, "name": "G1v3_12_after_exit"},
                    {"t": 62.0, "name": "G1v3_13_away"}, {"t": 96.0, "name": "G1v3_14_far_away"}])
# V4 walk (Phase 2 perspective validation). Keys only for the natural parts: walk in through the entry portal (W) and, after the
# program, walk straight back out through the return portal and away (S). The camera program (t relative to the first active
# window, ~5 s here) PLACES the first-person viewer at exact distances/offsets in front of WIN_001 (t:yaw:eye:dist:lat, cm):
# 10 m centre / strafe +-3 m, 3 m centre / crouch / stand / oblique +-30 deg, 1 m close, then 5 m and 10 m walking away.
# (Key-timed positioning proved fragile: run_persp_20261126_150503 pass1 walked into the window wall.)
walk4 = dict(walk3, name="G1_walk_v4_perspective", duration_s=100.0,
             keys=[{"key": "W", "t0": 1.0, "t1": 5.5}, {"key": "S", "t0": 29.5, "t1": 95.0}],
             shots=[{"t": 0.6, "name": "G1v4_01_outside_traffic"}]
                   + [{"t": 5.0 + 2.0 * i + 1.2, "name": "G1v4_%02d_%s" % (i + 2, n)} for i, n in enumerate(
                       ["c10m", "r10m", "l10m", "c3m", "crouch3m", "stand3m", "oblR3m", "oblL3m", "c1m", "away5m", "away10m"])]
                   + [{"t": 40.0, "name": "G1v4_13_walking_back"}, {"t": 60.0, "name": "G1v4_14_after_exit"},
                      {"t": 95.0, "name": "G1v4_15_far_away"}])
CAM_PROGRAM = ";".join("%s:%s:%s:%s:%s" % s for s in [
    (2, 0, 0, 1000, 0), (4, 0, 0, 1000, 300), (6, 0, 0, 1000, -300), (8, 0, 0, 300, 0), (10, 0, -60, 300, 0), (12, 0, 0, 300, 0),
    (14, 30, 0, 300, 0), (16, -30, 0, 300, 0), (18, 0, 0, 100, 0), (20, 0, 0, 500, 0), (22, 0, 0, 1000, 0)])
common = {"warmup_s": 10.0, "block_physical_input": True}
json.dump(dict(common, label="g1_walk_v4", out_dir=run.replace("\\", "/") + "/walk_v4", scenarios=[walk4], cam_program=CAM_PROGRAM),
          open(os.path.join(run, "spec_walk_v4.json"), "w"), indent=1)
json.dump(dict(common, label="g1_walk_v3", out_dir=run.replace("\\", "/") + "/walk_v3", scenarios=[walk3]),
          open(os.path.join(run, "spec_walk_v3.json"), "w"), indent=1)
json.dump(dict(common, label="g1_walk_v2", out_dir=run.replace("\\", "/") + "/walk_v2", scenarios=[walk2]),
          open(os.path.join(run, "spec_walk_v2.json"), "w"), indent=1)
json.dump(dict(common, label="g1_walk", out_dir=run.replace("\\", "/") + "/walk", scenarios=[walk]), open(os.path.join(run, "spec_walk.json"), "w"), indent=1)
json.dump(dict(common, label="g1_views", out_dir=run.replace("\\", "/") + "/views", probe_only=True, views=views, scenarios=[]),
          open(os.path.join(run, "spec_views.json"), "w"), indent=1)
print("specs", run, "start", start, "yaw", yaw)

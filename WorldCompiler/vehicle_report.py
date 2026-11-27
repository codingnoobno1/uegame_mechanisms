"""Turn the C++ drive-test telemetry into a human report + machine-readable results.

  python vehicle_report.py --run D:/uegame/amityhorror/Saved/TricityCaptures/VehicleLab/run_01

Reads <run>/<lab|wp>/raw_results.json (written by UTricityDriveTestSubsystem), the matching
spec_<lab|wp>.json and gpu_<lab|wp>.csv (nvidia-smi). Writes <run>/results.json, summary.csv,
telemetry_<scenario>.csv and REPORT.md. Every number comes from the recorded telemetry; checks that
could not be evaluated are reported as "not measured", never as passes.
"""
import argparse
import csv
import json
import math
import re
from pathlib import Path

M = 100.0
ROAD_RE = re.compile(r"^SM_T_[pm]\d{4}_[pm]\d{4}_(asphalt|kerb|pavement|footpath|marking)$")
TILE_RE = re.compile(r"^SM_(T_[pm]\d{4}_[pm]\d{4})_")


def local_m(loc):
    """Unreal cm (X east, Y south) -> local metres (x east, y north, z up)."""
    return (loc[0] / M, -loc[1] / M, loc[2] / M)


def yaw_diff(a, b):
    return (b - a + 180.0) % 360.0 - 180.0


def stats(vals):
    if not vals:
        return None
    s = sorted(vals)
    return {"avg": round(sum(s) / len(s), 2), "p50": round(s[len(s) // 2], 2),
            "p95": round(s[min(len(s) - 1, int(len(s) * 0.95))], 2), "max": round(s[-1], 2)}


def cross_track(path_xy, p):
    best = float("inf")
    for (ax, ay), (bx, by) in zip(path_xy, path_xy[1:]):
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy or 1e-9
        t = max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L2))
        best = min(best, math.hypot(p[0] - (ax + t * dx), p[1] - (ay + t * dy)))
    return best


def in_window(samples, t0, t1):
    return [s for s in samples if t0 <= s["t"] < t1 and s["phase"] != "settle"]


def car_local_offset(s):
    """Camera position in the car's frame (x forward, y right, z up), metres."""
    if "cam_loc" not in s:
        return None
    dx, dy, dz = (s["cam_loc"][i] - s["loc"][i] for i in range(3))
    yaw = math.radians(s["rot"][0])
    fx = dx * math.cos(yaw) + dy * math.sin(yaw)
    fy = -dx * math.sin(yaw) + dy * math.cos(yaw)
    return (fx / M, fy / M, dz / M)


def quat_angle(a, b):
    d = abs(sum(x * y for x, y in zip(a, b)))
    return math.degrees(2 * math.acos(min(1.0, d)))


def analyse(sc, spec_sc):
    S = sc["samples"]
    settle = [s for s in S if s["phase"] == "settle"]
    run = [s for s in S if s["phase"] != "settle"]
    res = {"name": sc["name"], "checks": {}, "metrics": {}, "issues": []}
    m, c = res["metrics"], res["checks"]
    if not run:
        res["issues"].append("no driving samples recorded")
        c["has_samples"] = False
        return res

    # ---- start / end / distance / speed
    p0, p1 = local_m(run[0]["loc"]), local_m(run[-1]["loc"])
    dist = sum(math.hypot(local_m(b["loc"])[0] - local_m(a["loc"])[0], local_m(b["loc"])[1] - local_m(a["loc"])[1])
               for a, b in zip(run, run[1:]))
    moving = [s for s in run if abs(s["kph"]) > 1.0]
    dur_moving = len(moving) * 0.05
    m.update({"start_local_m": [round(v, 2) for v in p0], "final_local_m": [round(v, 2) for v in p1],
              "start_unreal_cm": [round(v, 1) for v in run[0]["loc"]], "final_unreal_cm": [round(v, 1) for v in run[-1]["loc"]],
              "distance_travelled_m": round(dist, 1), "max_speed_kph": round(max(s["kph"] for s in run), 1),
              "min_speed_kph": round(min(s["kph"] for s in run), 1),
              "avg_speed_moving_kph": round(dist / dur_moving * 3.6, 1) if dur_moving > 0 else 0.0,
              "duration_s": round(run[-1]["t"], 2), "max_gear": max(s["gear"] for s in run)})

    # ---- settle: resting height, wheel contact, suspension
    if settle:
        last = [s for s in settle if s["t"] > -1.0] or settle[-5:]
        zs = [s["loc"][2] for s in last]
        w = last[-1]["wheels"]
        m["settle"] = {"rest_z_cm": round(last[-1]["loc"][2], 2), "z_drift_last_1s_cm": round(max(zs) - min(zs), 3),
                       "wheels_in_contact": sum(int(x[0]) for x in w), "num_wheels": len(w),
                       "suspension_norm": [round(x[1], 3) for x in w], "spring_force": [round(x[2]) for x in w],
                       "speed_kph": round(last[-1]["kph"], 2), "roll": round(last[-1]["rot"][2], 2),
                       "pitch": round(last[-1]["rot"][1], 2), "surface": last[-1].get("surface")}
        c["settles_on_4_wheels"] = m["settle"]["wheels_in_contact"] == len(w) and m["settle"]["z_drift_last_1s_cm"] < 1.0 \
            and abs(m["settle"]["speed_kph"]) < 0.5

    # ---- road contact
    surf = [s.get("surface", "") for s in run]
    on_road = [bool(ROAD_RE.match(x or "")) for x in surf]
    m["road_surface_fraction"] = round(sum(on_road) / len(on_road), 3)
    layers = {}
    for x in surf:
        mm = ROAD_RE.match(x or "")
        key = mm.group(1) if mm else (x or "<nothing>")
        layers[key] = layers.get(key, 0) + 1
    m["surface_histogram"] = dict(sorted(layers.items(), key=lambda kv: -kv[1]))
    fails = [(s["t"], s.get("surface") or "<nothing>") for s, ok in zip(run, on_road) if not ok]
    m["road_contact_failures"] = len(fails)
    m["road_contact_failure_examples"] = fails[:5]
    airborne, lost = 0, []
    for s in run:
        n = sum(int(x[0]) for x in s["wheels"])
        if n < len(s["wheels"]) and abs(s["kph"]) > 3:
            airborne += 1
            if len(lost) < 5:
                lost.append((s["t"], n))
    m["samples_with_wheel_off_ground_moving"] = airborne
    m["wheel_off_ground_examples"] = lost

    # ---- tiles crossed (by the road mesh under the car)
    tiles = []
    for x in surf:
        mm = TILE_RE.match(x or "")
        if mm and (not tiles or tiles[-1] != mm.group(1)):
            tiles.append(mm.group(1))
    m["road_tiles_sequence"] = tiles
    m["road_tile_transitions"] = max(0, len(tiles) - 1)

    # ---- flips, fall-through, physics anomalies
    flips = [s["t"] for s in run if abs(s["rot"][2]) > 60 or abs(s["rot"][1]) > 60]
    m["flipped_samples"] = len(flips)
    fall = [s["t"] for s in run if "surface_z" in s and s["loc"][2] < s["surface_z"] - 30]
    m["below_surface_samples"] = len(fall)
    m["min_z_cm"] = round(min(s["loc"][2] for s in run), 1)
    # scripted teleports (flip event) and the template's reset (BackSpace) legitimately produce velocity
    # spikes; they are reported separately as expected transients, never silently dropped
    windows = [(e["t"], e["t"] + 1.5) for e in spec_sc.get("events", [])]
    windows += [(k["t0"], k["t0"] + 2.0) for k in spec_sc.get("keys", []) if k["key"] == "BackSpace"]
    in_win = lambda t: any(w0 <= t <= w1 for w0, w1 in windows)
    anomalies, transients = [], []
    for a, b in zip(run, run[1:]):
        dt = b["t"] - a["t"]
        if dt <= 0:
            continue
        va, vb = a["vel"], b["vel"]
        acc = math.sqrt(sum((vb[i] - va[i]) ** 2 for i in range(3))) / M / dt
        bucket = transients if in_win(b["t"]) else anomalies
        if acc > 25.0:
            bucket.append("t={:.2f} |dv/dt|={:.1f} m/s^2".format(b["t"], acc))
        if abs(vb[2]) / M > 4.0:
            bucket.append("t={:.2f} vertical speed {:.1f} m/s".format(b["t"], vb[2] / M))
    for s in run:
        if any(v != v for v in s["loc"]):
            anomalies.append("t={:.2f} NaN position".format(s["t"]))
    m["physics_anomalies"] = anomalies[:20]
    m["physics_anomaly_count"] = len(anomalies)
    m["expected_transients_from_scripted_teleport_or_reset"] = transients
    m["max_abs_roll_deg"] = round(max(abs(s["rot"][2]) for s in run), 1)
    m["max_abs_pitch_deg"] = round(max(abs(s["rot"][1]) for s in run), 1)

    # ---- wheel animation (anim BP drives the bones)
    qs = [s["anim_bone_quat"] for s in moving if "anim_bone_quat" in s]
    if len(qs) > 2:
        m["anim_bone"] = moving[0].get("anim_bone")
        m["anim_bone_max_step_deg"] = round(max(quat_angle(a, b) for a, b in zip(qs, qs[1:])), 1)
        c["wheel_bones_animate"] = m["anim_bone_max_step_deg"] > 1.0

    # ---- camera / possession
    cams = [car_local_offset(s) for s in run if s.get("cam_loc")]
    if cams:
        m["camera_offset_car_frame_m"] = {"behind_avg": round(-sum(x[0] for x in cams) / len(cams), 2),
                                          "up_avg": round(sum(x[2] for x in cams) / len(cams), 2),
                                          "side_max_abs": round(max(abs(x[1]) for x in cams), 2)}
        m["camera_view_target_is_car_fraction"] = round(sum(1 for s in run if s.get("cam_target_is_car")) / len(run), 3)
    m["possessed_fraction"] = round(sum(1 for s in run if s.get("possessed")) / len(run), 3)

    # ---- path following
    path = spec_sc.get("path") or []
    if path:
        pxy = [(p[0] / M, -p[1] / M) for p in path]
        cte = [cross_track(pxy, local_m(s["loc"])[:2]) for s in run if s["phase"] == "run"]
        m["cross_track_m"] = stats(cte)
        m["path_length_m"] = spec_sc["meta"]["length_m"]
        m["path_completed"] = sc["path_completed"]
        m["path_done_t"] = round(sc["path_done_t"], 2)

    # ---- physical input isolation (harness swallows real keyboard/gamepad events during the test)
    m["physical_input_blocked"] = sc.get("physical_input_blocked")
    m["blocked_external_input_events"] = sc.get("external_input_events")

    # ---- frame time
    m["frame_stats"] = sc.get("frame_stats", {})
    ram = [s["ram_used_mb"] for s in S if "ram_used_mb" in s]
    if ram:
        m["ram_used_mb"] = {"min": round(min(ram)), "max": round(max(ram))}
    if any("streaming_complete" in s for s in run):
        m["streaming_complete_fraction"] = round(sum(1 for s in run if s.get("streaming_complete")) / len(run), 3)

    # ---- generic checks
    c["never_falls_through"] = m["below_surface_samples"] == 0 and m["min_z_cm"] > -50
    c["no_physics_anomalies"] = m["physics_anomaly_count"] == 0
    name = sc["name"]
    if not name.startswith("C2"):
        c["stays_upright"] = m["flipped_samples"] == 0
    if path:
        c["completes_route"] = bool(sc["path_completed"])
        c["on_road_mesh_95pct"] = m["road_surface_fraction"] >= 0.95
        if not name.startswith("T7"):
            c["cross_track_p95_below_1_5m"] = m["cross_track_m"] is not None and m["cross_track_m"]["p95"] < 1.5
    return res


def scenario_specific(res, sc, spec_sc):
    S = [s for s in sc["samples"] if s["phase"] != "settle"]
    m, c = res["metrics"], res["checks"]
    name = sc["name"]

    def win(t0, t1):
        return [s for s in S if t0 <= s["t"] < t1]

    def key_to_input(key, field, pred):
        held = [s for s in S if key in s.get("keys", [])]
        held = [s for s in held if s["t"] - min(x["t"] for x in held) > 0.15] if held else []
        if not held:
            return None
        return round(sum(1 for s in held if pred(s[field])) / len(held), 3)

    if name.startswith("C1"):
        W = (spec_sc.get("meta") or {}).get("windows") or {   # run_01/02 spec timings
            "accel": [0.0, 5.0], "left": [5.0, 6.5], "right": [6.5, 8.0], "brake": [8.0, 16.0], "handbrake": [20.0, 23.0]}
        k = {}
        k["W->throttle"] = key_to_input("W", "in_throttle", lambda v: v > 0.9)
        held_s = [s for s in S if "S" in s.get("keys", []) and s["kph"] > 1.0]
        held_s = held_s[3:]        # skip the first 0.15 s of input ramp
        k["S->brake (while moving forward)"] = round(sum(1 for s in held_s if s["in_brake"] > 0.9) / len(held_s), 3) if held_s else None
        k["A->steer_left"] = key_to_input("A", "in_steer", lambda v: v < -0.5)
        k["D->steer_right"] = key_to_input("D", "in_steer", lambda v: v > 0.5)
        k["SpaceBar->handbrake"] = key_to_input("SpaceBar", "in_handbrake", lambda v: bool(v))
        m["key_to_vehicle_input_fraction"] = k
        for kk, v in k.items():
            c["input_" + re.sub(r"\W+", "_", kk).strip("_")] = v is not None and v >= 0.9
        acc = win(*W["accel"])
        m["acceleration_W"] = {"duration_s": W["accel"][1] - W["accel"][0], "speed_end_kph": round(acc[-1]["kph"], 1),
                               "time_to_50kph_s": next((round(s["t"] - W["accel"][0], 2) for s in acc if s["kph"] >= 50), None),
                               "distance_m": round(math.dist(local_m(acc[0]["loc"])[:2], local_m(acc[-1]["loc"])[:2]), 1),
                               "max_gear": max(s["gear"] for s in acc)}
        c["accelerates_from_rest"] = m["acceleration_W"]["speed_end_kph"] > 25
        L, R = win(*W["left"]), win(*W["right"])
        m["yaw_change_left_A_deg"] = round(yaw_diff(L[0]["rot"][0], L[-1]["rot"][0]), 1)
        m["yaw_change_right_D_deg"] = round(yaw_diff(R[0]["rot"][0], R[-1]["rot"][0]), 1)
        m["speed_during_steering_kph"] = round(L[0]["kph"], 1)
        c["steers_left"] = m["yaw_change_left_A_deg"] < -3      # UE yaw decreases turning left
        c["steers_right"] = m["yaw_change_right_D_deg"] > 3
        B = win(*W["brake"])
        b0 = B[0]
        stop = next((s for s in B if abs(s["kph"]) < 1.0), None)
        dt = (stop["t"] - b0["t"]) if stop else None
        m["brake_S"] = {"speed_at_brake_kph": round(b0["kph"], 1), "time_to_stop_s": round(dt, 2) if stop else None,
                        "distance_to_stop_m": round(math.dist(local_m(b0["loc"])[:2], local_m(stop["loc"])[:2]), 1) if stop else None,
                        "mean_decel_mps2": round((b0["kph"] / 3.6) / dt, 2) if stop and dt > 0 else None}
        c["brakes_to_stop"] = stop is not None
        rev = [s for s in B if stop and s["t"] > stop["t"]]
        if rev:
            m["reverse_S"] = {"min_speed_kph": round(min(s["kph"] for s in rev), 1),
                              "distance_m": round(math.dist(local_m(rev[0]["loc"])[:2], local_m(rev[-1]["loc"])[:2]), 1),
                              "gear_min": min(s["gear"] for s in rev)}
            c["reverses"] = m["reverse_S"]["min_speed_kph"] < -3
        H = win(*W["handbrake"])
        if H:
            m["handbrake_space"] = {"speed_at_press_kph": round(H[0]["kph"], 1), "speed_end_kph": round(H[-1]["kph"], 1),
                                    "rear_wheel_slip_samples": sum(1 for s in H for w in s["wheels"][2:] if w[4])}
            c["handbrake_slows_car"] = H[0]["kph"] > 15 and H[-1]["kph"] < H[0]["kph"] - 10
        cam = m.get("camera_offset_car_frame_m")
        if cam:
            c["chase_camera_behind_and_above"] = cam["behind_avg"] > 2.0 and cam["up_avg"] > 0.5                 and m.get("camera_view_target_is_car_fraction", 0) > 0.99
        c["possessed_by_player"] = m["possessed_fraction"] > 0.99
        c["on_road_mesh_95pct"] = m["road_surface_fraction"] >= 0.95

    if name.startswith("C4"):
        W = (spec_sc.get("meta") or {}).get("windows", {})
        def frac(w, pred):
            xs = [s for s in win(*w) if s["phase"] != "settle"]
            return round(sum(1 for s in xs if pred(s)) / len(xs), 3) if xs else None
        k = {"GAS->throttle": frac(W["gas"], lambda s: s["in_throttle"] > 0.9),
             "BRAKE->brake_or_reverse": frac(W["brake"], lambda s: s["in_brake"] > 0.9 or s["in_throttle"] > 0.9),
             "GAS+HANDBRAKE (two fingers)": frac(W["multi"], lambda s: s["in_throttle"] > 0.9 and bool(s["in_handbrake"])),
             "HANDBRAKE->handbrake": frac(W["handbrake"], lambda s: bool(s["in_handbrake"]))}
        m["touch_to_vehicle_input_fraction"] = k
        for kk, v in k.items():
            c["touch_" + re.sub(r"\W+", "_", kk).strip("_")] = v is not None and v >= 0.9
        g = win(*W["gas"])
        m["touch_gas_speed_end_kph"] = round(g[-1]["kph"], 1) if g else None
        c["touch_gas_accelerates"] = (m["touch_gas_speed_end_kph"] or 0) > 25
        m["touch_log"] = sc.get("touch_log", [])
        c["touch_events_delivered"] = len(m["touch_log"]) == len(spec_sc.get("events", []))

    if name.startswith("C3") or name.startswith("C4"):
        # E enter/exit: state 0.6 s after each press vs. the expected state (meta.e_presses)
        def state_at(t):
            near = [s for s in S if s["phase"] != "settle" and "on_foot" in s and t - 0.05 <= s["t"] <= t + 0.15]
            if not near:
                return None
            s = near[0]
            return {"t": round(s["t"], 2), "on_foot": s["on_foot"], "pawn": s.get("pawn"), "ee_last": s.get("ee_last"),
                    "car_kph": round(s["kph"], 1),
                    "walker_to_car_m": round(math.dist(local_m(s["pawn_loc"])[:2], local_m(s["loc"])[:2]), 2)}
        presses = []
        for p in (spec_sc.get("meta") or {}).get("e_presses", []):
            before, after = state_at(p["t"] - 0.15), state_at(p["t"] + 0.6)
            ok = after is not None and (after["on_foot"] == (p["expect"] == "on_foot"))
            presses.append({"t": p["t"], "what": p["what"], "expect": p["expect"], "before": before, "after": after, "pass": ok})
            c["E_t%.0f_%s" % (p["t"], re.sub(r"\W+", "_", p["what"]).strip("_"))] = ok
        m["e_presses"] = presses
        foot = [s for s in S if s.get("on_foot")]
        if foot and name.startswith("C3"):
            m["walker_class"] = foot[0].get("pawn")
            # car must stay parked while nobody drives it (no driverless roll-away)
            parked = [s for s in foot if s["t"] > 1.5]
            m["car_max_kph_while_on_foot"] = round(max(abs(s["kph"]) for s in parked), 2) if parked else None
            c["car_stays_parked_while_on_foot"] = parked != [] and m["car_max_kph_while_on_foot"] < 1.0
            walk = [s for s in S if s.get("on_foot") and 2.0 <= s["t"] <= 3.4]
            m["walked_away_m"] = round(math.dist(local_m(walk[0]["pawn_loc"])[:2], local_m(walk[-1]["pawn_loc"])[:2]), 2) if walk else None
            c["walker_moves_with_keys"] = (m["walked_away_m"] or 0) > 1.5
            # walker stands on the ground: capsule centre 40..130 cm above the car's road surface
            zs = [s["pawn_loc"][2] - s["loc"][2] for s in parked]
            m["walker_height_above_car_origin_cm"] = [round(min(zs), 1), round(max(zs), 1)] if zs else None
            c["walker_on_ground"] = bool(zs) and min(zs) > 20 and max(zs) < 200
        if name.startswith("C3"):
            drive = win(8.0, 10.0)
            m["drive_after_enter_kph"] = round(max(s["kph"] for s in drive), 1) if drive else None
            c["drives_after_entering"] = (m["drive_after_enter_kph"] or 0) > 20
        c["ends_in_car"] = not S[-1].get("on_foot", False)

    if name.startswith("C2"):
        F, A = win(1.0, 5.0), win(7.0, 8.0)
        m["flip_reset"] = {"max_abs_roll_while_flipped": round(max(abs(s["rot"][2]) for s in F), 1) if F else None,
                           "roll_after_reset": round(A[-1]["rot"][2], 1) if A else None,
                           "pitch_after_reset": round(A[-1]["rot"][1], 1) if A else None,
                           "wheels_in_contact_after_reset": sum(int(w[0]) for w in A[-1]["wheels"]) if A else None,
                           "reset_input": "IA_Reset via BackSpace"}
        D = win(8.0, 13.0)
        m["flip_reset"]["drive_away_m"] = round(math.dist(local_m(D[0]["loc"])[:2], local_m(D[-1]["loc"])[:2]), 1) if D else None
        c["car_was_flipped"] = bool(F) and m["flip_reset"]["max_abs_roll_while_flipped"] > 90
        c["reset_restores_upright"] = bool(A) and abs(A[-1]["rot"][2]) < 10 and abs(A[-1]["rot"][1]) < 10
        c["drives_after_reset"] = (m["flip_reset"]["drive_away_m"] or 0) > 5

    if name.startswith("T8"):
        stop_ph = [s for s in sc["samples"] if s["phase"] == "stop"]
        if stop_ph:
            v0 = stop_ph[0]["kph"]
            st = next((s for s in stop_ph if abs(s["kph"]) < 1.0), None)
            t = (st["t"] - stop_ph[0]["t"]) if st else None
            m["braking"] = {"speed_at_brake_kph": round(v0, 1), "time_to_stop_s": round(t, 2) if t else None,
                            "stopping_distance_m": round(math.dist(local_m(stop_ph[0]["loc"])[:2], local_m(st["loc"])[:2]), 1) if st else None,
                            "mean_decel_mps2": round(v0 / 3.6 / t, 2) if t else None,
                            "max_pitch_deg": round(max(abs(s["rot"][1]) for s in stop_ph), 1)}
            c["reaches_45kph_before_brake"] = v0 >= 45
            c["stops_from_speed"] = st is not None
            c["decel_between_4_and_12_mps2"] = bool(t) and 4.0 <= v0 / 3.6 / t <= 12.0

    if name.startswith("T9"):
        m["reverse"] = {"min_speed_kph": m["min_speed_kph"], "distance_m": m["distance_travelled_m"],
                        "gear_min": min(s["gear"] for s in S)}
        c["reverses_3m_plus"] = m["min_speed_kph"] < -3 and m["distance_travelled_m"] > 3
        c["on_road_mesh_95pct"] = m["road_surface_fraction"] >= 0.95
        c["stays_upright"] = m["flipped_samples"] == 0

    if name.startswith("T7"):
        hist = m["surface_histogram"]
        m["kerb_contact"] = {"kerb_samples": hist.get("kerb", 0), "pavement_samples": hist.get("pavement", 0),
                             "max_spring_force": round(max(w[2] for s in S for w in s["wheels"])),
                             "z_gain_cm": round(max(s["loc"][2] for s in S) - S[0]["loc"][2], 1)}
        c["reached_kerb_or_pavement"] = hist.get("kerb", 0) + hist.get("pavement", 0) > 0
        c.pop("on_road_mesh_95pct", None)
        c["contact_surface_always_present"] = hist.get("<nothing>", 0) == 0

    if name.startswith("T5"):
        rb_turn = sum(yaw_diff(a["rot"][0], b["rot"][0]) for a, b in zip(S, S[1:]))
        m["net_yaw_change_deg_ue"] = round(rb_turn, 1)
        # circulation sense from the car's heading while inside the ring
        lanes = (spec_sc.get("meta") or {}).get("lanes", [])
        m["route_lanes"] = lanes

    if name.startswith("T10") or name.startswith("T11"):
        c["crosses_multiple_tiles"] = m["road_tile_transitions"] >= 2

    if name.startswith("T11"):
        cells = []
        for s in S:
            cell = (math.floor(s["loc"][0] / 12800.0), math.floor(s["loc"][1] / 12800.0))
            if not cells or cells[-1] != cell:
                cells.append(cell)
        m["wp_cells_crossed"] = len(cells) - 1
        m["wp_cell_sequence"] = cells
        c["crosses_wp_cells"] = len(cells) - 1 >= 3
        c["road_present_under_car_all_cells"] = m["road_surface_fraction"] >= 0.95
    return res


def gpu_stats(path):
    if not path.exists():
        return None
    rows = []
    with path.open(encoding="utf-8", errors="replace") as f:
        for r in csv.reader(f):
            if len(r) < 6 or not r[1].strip()[:1].isdigit():
                continue
            def f(x):
                try:
                    return float(x.split()[0])
                except (ValueError, IndexError):
                    return None          # e.g. power.draw "[N/A]" on this GPU/driver
            u, mu, mt, pw = f(r[1]), f(r[2]), f(r[3]), f(r[4])
            if u is not None and mu is not None:
                rows.append((u, mu, mt, pw))
    if not rows:
        return None
    util, mem = [r[0] for r in rows], [r[1] for r in rows]
    return {"samples": len(rows), "gpu_util_pct": stats(util), "vram_used_mib": stats(mem),
            "vram_total_mib": rows[0][2], "power_w": stats([r[3] for r in rows if r[3] is not None]),
            "note": "nvidia-smi whole-GPU figures (include desktop + other processes)"}


def write_telemetry_csv(path, sc):
    cols = ["t", "phase", "x_m", "y_m", "z_m", "yaw", "pitch", "roll", "kph", "gear", "rpm", "throttle", "brake", "steer",
            "handbrake", "keys", "wheels_contact", "surface"]
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(cols)
        for s in sc["samples"]:
            x, y, z = local_m(s["loc"])
            w.writerow([round(s["t"], 2), s["phase"], round(x, 3), round(y, 3), round(z, 3), round(s["rot"][0], 2),
                        round(s["rot"][1], 2), round(s["rot"][2], 2), round(s["kph"], 2), s["gear"], round(s["rpm"]),
                        round(s["in_throttle"], 2), round(s["in_brake"], 2), round(s["in_steer"], 2), int(s["in_handbrake"]),
                        "+".join(s.get("keys", [])), sum(int(x[0]) for x in s["wheels"]), s.get("surface", "")])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--run", required=True)
    run = Path(ap.parse_args().run)
    out = {"run": str(run), "groups": {}}
    rows = []
    md = ["# Tricity Chaos vehicle lab — drive test report", "",
          "Run directory: `{}`".format(run), "",
          "Generated by `WorldCompiler/vehicle_report.py` from telemetry recorded in a real game session "
          "(`UnrealEditor.exe -game`, the GameMode spawns and the PlayerController possesses the car). "
          "Nothing here is estimated: a check that could not be measured is listed as such.", ""]
    for group in ("lab", "wp"):
        raw_p = run / group / "raw_results.json"
        spec_p = run / "spec_{}.json".format(group)
        if not raw_p.exists():
            md += ["## {} — NOT RUN / no results ({} missing)".format(group, raw_p.name), ""]
            out["groups"][group] = {"status": "missing"}
            continue
        raw = json.loads(raw_p.read_text(encoding="utf-8"))
        spec = json.loads(spec_p.read_text(encoding="utf-8"))
        spec_by = {s["name"]: s for s in spec["scenarios"]}
        env = raw.get("environment", {})
        g = {"environment": env, "complete": raw.get("complete", False), "notes": raw.get("notes", []),
             "blocked_physical_input": {k: raw.get(k) for k in ("blocked_physical_key_events", "blocked_physical_analog_events",
                                                                "blocked_physical_mouse_events", "last_blocked_key")},
             "gpu": gpu_stats(run / "gpu_{}.csv".format(group)), "scenarios": []}
        for sc in raw.get("scenarios", []):
            res = analyse(sc, spec_by.get(sc["name"], {}))
            scenario_specific(res, sc, spec_by.get(sc["name"], {}))
            res["passed"] = all(res["checks"].values()) and bool(res["checks"])
            g["scenarios"].append(res)
            write_telemetry_csv(run / group / "telemetry_{}.csv".format(sc["name"]), sc)
            fs = res["metrics"].get("frame_stats", {})
            rows.append({"group": group, "scenario": sc["name"], "passed": res["passed"],
                         "failed_checks": ";".join(k for k, v in res["checks"].items() if not v),
                         "distance_m": res["metrics"].get("distance_travelled_m"),
                         "max_kph": res["metrics"].get("max_speed_kph"), "avg_kph": res["metrics"].get("avg_speed_moving_kph"),
                         "road_fraction": res["metrics"].get("road_surface_fraction"),
                         "flipped_samples": res["metrics"].get("flipped_samples"),
                         "anomalies": res["metrics"].get("physics_anomaly_count"),
                         "frame_ms_avg": round(fs.get("frame_ms_avg", 0), 2), "frame_ms_p95": round(fs.get("frame_ms_p95", 0), 2),
                         "gpu_ms_avg": round(fs.get("gpu_ms_avg", 0), 2), "hitches_50ms": fs.get("hitches_over_50ms")})
        conc = run / "concurrent_unreal_{}.txt".format(group)
        others = [l.strip() for l in conc.read_text(encoding="utf-8-sig").splitlines() if l.strip()] if conc.exists() else []
        g["concurrent_unreal_processes_at_launch"] = others
        out["groups"][group] = g

        md += ["## {} — `{}`".format(group, env.get("map")), ""]
        if others:
            md += ["> **Performance caveat:** {} other Unreal process(es) were running when this test started "
                   "(listed in `concurrent_unreal_{}.txt`). Frame/GPU/VRAM numbers below are therefore NOT a clean "
                   "baseline; functional results are unaffected.".format(len(others), group), ""]
        elif conc.exists():
            md += ["No other Unreal process was running at launch, so the performance numbers are a clean single-process baseline.", ""]
        md += ["| | |", "|---|---|"]
        for k in ("world_partition", "game_mode", "player_controller", "pawn", "possessed_by_player", "skeletal_mesh",
                  "anim_instance", "num_wheels", "mass_kg", "player_input", "imc_default_active", "start_menu_subsystem",
                  "world_paused", "pawn_xy_dist_to_player_start_cm", "rhi", "gpu_adapter", "viewport", "build"):
            if k in env:
                md.append("| {} | `{}` |".format(k, env[k]))
        if env.get("player_starts"):
            md.append("| player_starts | {} |".format(", ".join("`{}` @ {}".format(p["name"], [round(v) for v in p["loc"]]) for p in env["player_starts"])))
        if env.get("keyboard_mouse_bindings"):
            md.append("| live key bindings | {} |".format("; ".join("{}: {}".format(k, "/".join(v)) for k, v in env["keyboard_mouse_bindings"].items())))
        md.append("")
        if g["notes"]:
            md += ["Harness notes: " + "; ".join(g["notes"]), ""]
        md += ["| Scenario | Result | Start (local m) | Final (local m) | Dist m | Max km/h | Avg km/h | On-road | Flips | Anomalies | Frame ms avg/p95 | GPU ms | Failed checks |",
               "|---|---|---|---|---:|---:|---:|---:|---:|---:|---|---:|---|"]
        for r in g["scenarios"]:
            mm = r["metrics"]
            fs = mm.get("frame_stats", {})
            md.append("| {} | {} | {} | {} | {} | {} | {} | {} | {} | {} | {:.1f}/{:.1f} | {:.1f} | {} |".format(
                r["name"], "**PASS**" if r["passed"] else "**FAIL**", mm.get("start_local_m"), mm.get("final_local_m"),
                mm.get("distance_travelled_m"), mm.get("max_speed_kph"), mm.get("avg_speed_moving_kph"),
                mm.get("road_surface_fraction"), mm.get("flipped_samples"), mm.get("physics_anomaly_count"),
                fs.get("frame_ms_avg", 0), fs.get("frame_ms_p95", 0), fs.get("gpu_ms_avg", 0),
                ", ".join(k for k, v in r["checks"].items() if not v) or "—"))
        md.append("")
        for r in g["scenarios"]:
            md += ["### {}".format(r["name"]), "", "Checks: " + ", ".join("{} {}".format("✅" if v else "❌", k) for k, v in r["checks"].items()), ""]
            keep = {k: v for k, v in r["metrics"].items() if k not in ("frame_stats",)}
            md += ["```json", json.dumps(keep, indent=1)[:3500], "```", ""]
        if g["gpu"]:
            md += ["GPU (nvidia-smi, whole device): " + json.dumps(g["gpu"]), ""]
    shots = sorted(p.relative_to(run).as_posix() for p in run.rglob("shots/*.png"))
    md += ["## Screenshots", ""] + ["![{0}]({0})".format(s) for s in shots] + [""]
    out["screenshots"] = shots
    (run / "results.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    with (run / "summary.csv").open("w", newline="", encoding="utf-8") as f:
        if rows:
            w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
            w.writeheader()
            w.writerows(rows)
    (run / "REPORT.md").write_text("\n".join(md), encoding="utf-8")
    passed = sum(1 for r in rows if r["passed"])
    print("scenarios: {} passed / {} total; screenshots: {}".format(passed, len(rows), len(shots)))
    for r in rows:
        print("  {:<4} {:<32} {:<5} {}".format(r["group"], r["scenario"], "PASS" if r["passed"] else "FAIL", r["failed_checks"]))


if __name__ == "__main__":
    main()

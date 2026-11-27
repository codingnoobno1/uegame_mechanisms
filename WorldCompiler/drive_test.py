"""Automated Simulate-in-Editor drive test for the Chaos test vehicle (needs a GPU + windowed editor).

UE 5.3's Python can start Simulate (editor_play_simulate) but not a possessed PIE session, so the
test spawns the SportsCar pawn itself at the lab PlayerStart and disables
requires_controller_for_inputs so scripted inputs reach the Chaos movement component. This
exercises real vehicle physics, suspension, gearbox, wheel animation and road collision; it does
NOT exercise the keyboard/Enhanced Input bindings or the template's chase camera (press Play for that).

  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" /Game/Tricity_UT/Simulation/Tricity_VehicleLab ^
      -ExecCmds="py D:/uegame/amityhorror/WorldCompiler/drive_test.py" -unattended -nosplash -NoAmityStartMenu

Starts Simulate, spawns the SportsCar pawn, feeds scripted inputs straight into the
ChaosWheeledVehicleMovementComponent, samples telemetry every 0.25 s, takes two in-game
HighResShot screenshots (editor camera chases the car), ends the session, writes Saved/TricityVehicleTest/report.json and quits.
"""
import json
import math
import os

import unreal

OUT_DIR = os.path.join(unreal.Paths.project_saved_dir(), "TricityVehicleTest")
M = 100.0
# (start_s, end_s, throttle, brake, steering, label)
PHASES = [(0.0, 1.5, 0.0, 0.0, 0.0, "settle"),
          (1.5, 9.5, 1.0, 0.0, 0.0, "accelerate"),
          (9.5, 12.5, 0.5, 0.0, 0.45, "turn"),
          (12.5, 16.5, 0.0, 1.0, 0.0, "brake"),
          (16.5, 20.0, 0.0, 1.0, 0.0, "reverse"),     # template: brake while stopped = reverse
          (20.0, 21.0, 0.0, 0.0, 0.0, "coast")]
SHOTS = {5.0: "drive_accelerating", 11.0: "drive_turning"}

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
PAWN_BP = "/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn"
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
st = {"phase": "boot", "t": 0.0, "since_pie": 0.0, "drive_t": None, "samples": [], "dts": [], "pawn": None,
      "mov": None, "shots_done": set(), "next_sample": 0.0, "handle": None, "wheel_bone": None,
      "wheel_rot": [], "boot_wait": 20.0, "notes": []}


def phase_at(t):
    for p in PHASES:
        if p[0] <= t < p[1]:
            return p
    return None


def under_car(world, loc):
    hit = unreal.SystemLibrary.line_trace_single(world, loc + unreal.Vector(0, 0, 50), loc - unreal.Vector(0, 0, 300),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [st["pawn"]],
                                                 unreal.DrawDebugTrace.NONE, True).to_tuple()
    a = hit[9]
    return (a.get_actor_label() if a else None), (round(hit[4].z, 1) if hit[0] else None)


def find_wheel_bone(mesh):
    try:
        names = [str(mesh.get_bone_name(i)) for i in range(mesh.get_num_bones())]
    except Exception as exc:
        st["notes"].append("bone list failed: {}".format(exc))
        return None
    st["notes"].append("bones: " + ", ".join(names[:20]))
    wheels = [n for n in names if "wheel" in n.lower() or "tire" in n.lower()]
    return wheels[0] if wheels else None


def finish():
    st["phase"] = "done"
    try:
        level_sub.editor_request_end_play()     # ends Simulate too
    except Exception:
        pass
    s = st["samples"]
    rep = {"samples": s, "notes": st["notes"]}
    if s:
        def phase_samples(name):
            return [x for x in s if x["phase"] == name]
        acc, brk, rev, trn = (phase_samples(n) for n in ("accelerate", "brake", "reverse", "turn"))
        start = s[0]["pos_m"]
        end_acc = acc[-1]["pos_m"] if acc else start
        dts = sorted(st["dts"])
        on_road = [x for x in acc + trn if x["under"] and "Road" in x["under"]]
        yaw_change = (trn[-1]["yaw"] - trn[0]["yaw"]) if len(trn) > 1 else 0.0
        yaw_change = (yaw_change + 180) % 360 - 180
        wr = st["wheel_rot"]
        rep["summary"] = {
            "pawn_class": st["pawn"].get_class().get_name() if st["pawn"] else None,
            "distance_accelerating_m": round(math.hypot(end_acc[0] - start[0], end_acc[1] - start[1]), 1),
            "max_speed_kph": round(max(x["speed_kph"] for x in s), 1),
            "max_gear": max(x["gear"] for x in s),
            "speed_end_of_brake_kph": brk[-1]["speed_kph"] if brk else None,
            "min_speed_reverse_kph": round(min(x["speed_kph"] for x in rev), 1) if rev else None,
            "yaw_change_while_turning_deg": round(yaw_change, 1),
            "on_road_fraction_driving": round(len(on_road) / max(1, len(acc + trn)), 3),
            "max_abs_roll_deg": round(max(abs(x["roll"]) for x in s), 1),
            "max_abs_pitch_deg": round(max(abs(x["pitch"]) for x in s), 1),
            "min_z_m": round(min(x["pos_m"][2] for x in s), 3),
            "wheel_bone": st["wheel_bone"],
            "wheel_bone_rotation_changed": len(wr) > 2 and any(abs(a - b) > 1.0 for a, b in zip(wr, wr[1:])),
            "frame_ms_avg": round(1000 * sum(dts) / len(dts), 2) if dts else None,
            "frame_ms_p95": round(1000 * dts[int(0.95 * (len(dts) - 1))], 2) if dts else None,
            "frame_ms_max": round(1000 * dts[-1], 2) if dts else None,
            "frames": len(dts),
        }
        sm = rep["summary"]
        rep["checks"] = {
            "drives_forward_50m": sm["distance_accelerating_m"] >= 50,
            "reaches_40kph": sm["max_speed_kph"] >= 40,
            "shifts_gears": sm["max_gear"] >= 2,
            "steers": abs(sm["yaw_change_while_turning_deg"]) >= 15,
            "brakes_to_stop": sm["speed_end_of_brake_kph"] is not None and abs(sm["speed_end_of_brake_kph"]) < 3,
            "reverses": sm["min_speed_reverse_kph"] is not None and sm["min_speed_reverse_kph"] <= -3,
            "stays_on_road_mesh": sm["on_road_fraction_driving"] >= 0.8,
            "stays_upright": sm["max_abs_roll_deg"] < 30 and sm["max_abs_pitch_deg"] < 30,
            "never_falls_through": sm["min_z_m"] > -0.5,
            "wheels_animate": sm["wheel_bone_rotation_changed"],
        }
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(os.path.join(OUT_DIR, "report.json"), "w", encoding="utf-8") as f:
        json.dump(rep, f, indent=2)
    unreal.log("[TricityDrive] REPORT " + json.dumps({"summary": rep.get("summary"), "checks": rep.get("checks")}))
    unreal.unregister_slate_post_tick_callback(st["handle"])
    unreal.SystemLibrary.quit_editor()


def tick(dt):
    st["t"] += dt
    if st["phase"] == "done":
        return
    try:
        if st["phase"] == "boot":
            if st["t"] < st["boot_wait"]:            # let shaders/assets settle before PIE
                return
            # place the car in the editor level at the PlayerStart (not saved); Simulate copies
            # it into the play world. Python can't spawn into the play world directly in 5.3.
            eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            ps = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]
            if not ps:
                st["notes"].append("no PlayerStart in lab")
                finish()
                return
            car = eas.spawn_actor_from_class(unreal.load_asset(PAWN_BP).generated_class(),
                                             ps[0].get_actor_location(), ps[0].get_actor_rotation())
            car.set_actor_label("TEST_SportsCar")
            level_sub.editor_play_simulate()
            st["phase"] = "wait_pie"
            unreal.log("[TricityDrive] Simulate requested")
            return
        worlds = unreal.EditorLevelLibrary.get_pie_worlds(False)
        world = worlds[0] if worlds else None
        if st["phase"] == "wait_pie":
            st["since_pie"] += dt
            pawn = None
            if world is not None and st["since_pie"] > 1.0:
                cars = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.WheeledVehiclePawn)
                pawn = cars[0] if cars else None
            if pawn is not None:
                st["pawn"] = pawn
                st["mov"] = pawn.get_component_by_class(unreal.ChaosWheeledVehicleMovementComponent)
                st["mov"].set_editor_property("requires_controller_for_inputs", False)
                mesh = pawn.get_component_by_class(unreal.SkeletalMeshComponent)
                st["mesh"] = mesh
                st["wheel_bone"] = find_wheel_bone(mesh) if mesh else None
                st["notes"].append("pawn={} movement={} anim={}".format(
                    pawn.get_class().get_name(), st["mov"] is not None,
                    mesh.get_anim_instance().get_class().get_name() if mesh and mesh.get_anim_instance() else None))
                st["phase"] = "drive"
                st["drive_t"] = 0.0
                unreal.log("[TricityDrive] driving " + st["notes"][-1])
            elif st["since_pie"] > 60:
                st["notes"].append("no player pawn after 60 s of PIE")
                finish()
            return
        if st["phase"] == "drive":
            if world is None:
                st["notes"].append("PIE world vanished")
                finish()
                return
            st["drive_t"] += dt
            st["dts"].append(dt)
            t = st["drive_t"]
            p = phase_at(t)
            if p is None:
                finish()
                return
            mov = st["mov"]
            mov.set_throttle_input(p[2])
            mov.set_brake_input(p[3])
            mov.set_steering_input(p[4])
            mov.set_handbrake_input(False)
            # chase camera for the screenshots: 9 m behind, 3.5 m up, looking at the car
            pl, pr = st["pawn"].get_actor_location(), st["pawn"].get_actor_rotation()
            fwd = unreal.MathLibrary.get_forward_vector(unreal.Rotator(roll=0.0, pitch=0.0, yaw=pr.yaw))
            cam = pl - fwd * 900.0 + unreal.Vector(0, 0, 350.0)
            ues.set_level_viewport_camera_info(cam, unreal.MathLibrary.find_look_at_rotation(cam, pl + unreal.Vector(0, 0, 80)))
            for at, name in SHOTS.items():
                if t >= at and name not in st["shots_done"]:
                    st["shots_done"].add(name)
                    unreal.SystemLibrary.execute_console_command(world, "HighResShot 1600x900 filename=" + name)
            if t >= st["next_sample"]:
                st["next_sample"] += 0.25
                pawn = st["pawn"]
                loc, rot = pawn.get_actor_location(), pawn.get_actor_rotation()
                under, under_z = under_car(world, loc)
                if st["wheel_bone"]:
                    st["wheel_rot"].append(st["mesh"].get_socket_rotation(st["wheel_bone"]).pitch)
                st["samples"].append({
                    "t": round(t, 2), "phase": p[5],
                    "pos_m": [round(loc.x / M, 2), round(-loc.y / M, 2), round(loc.z / M, 3)],
                    "yaw": round(rot.yaw, 1), "roll": round(rot.roll, 1), "pitch": round(rot.pitch, 1),
                    "speed_kph": round(mov.get_forward_speed() * 0.036, 1), "gear": mov.get_current_gear(),
                    "under": under, "under_z_cm": under_z})
    except Exception as exc:
        st["notes"].append("error: {}".format(exc))
        unreal.log_error("[TricityDrive] {}".format(exc))
        finish()


st["handle"] = unreal.register_slate_post_tick_callback(tick)
unreal.log("[TricityDrive] armed; PIE in {} s".format(st["boot_wait"]))

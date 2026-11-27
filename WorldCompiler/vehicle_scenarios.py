"""Build drive-test specs for the C++ harness (UTricityDriveTestSubsystem) from the compiled lane graph.

  python vehicle_scenarios.py --out <run_dir>            # writes <run_dir>/spec_lab.json and spec_wp.json

Every route is made of real left-hand-traffic lanes from lanes.json, chained through real lane
connections, so the car is tested on the generated road meshes it would use in the game.
Units in the spec are Unreal (cm, X = East, Y = South); yaw is Unreal yaw in degrees.
"""
import argparse
import json
import math
from pathlib import Path

HERE = Path(__file__).resolve().parent
COMPILED = HERE / "WorldData" / "Compiled" / "mohali_82a_amity"
LAB_WINDOW_M = (-384.0, 256.0, -384.0, 256.0)     # tiles -3..1 of 128 m, as built by setup_vehicle_lab.py
M = 100.0
SPAWN_Z_CM = 70.0
A_LAT = 2.5                                       # m/s^2 lateral limit for the speed profile


def load():
    doc = json.loads((COMPILED / "lanes.json").read_text(encoding="utf-8"))
    lanes = {l["id"]: l for l in doc["lanes"]}
    nxt = {}
    for c in doc["connections"]:
        nxt.setdefault(c["from"], []).append(c)
    roads = {r["id"]: r for r in json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))["roads"]}
    return lanes, nxt, roads


def inside(p, win, margin=12.0):
    return win[0] + margin < p[0] < win[1] - margin and win[2] + margin < p[1] < win[3] - margin


def resample(pts, step=2.0):
    out = [pts[0]]
    for a, b in zip(pts, pts[1:]):
        d = math.dist(a, b)
        n = max(1, int(d // step))
        for i in range(1, n + 1):
            t = i / n
            q = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            if math.dist(q, out[-1]) > 0.2:
                out.append(q)
    return out


def heading(a, b):
    return math.atan2(b[1] - a[1], b[0] - a[0])


def profile(pts, vmax_list):
    """Per-point target speed: lane limit, capped by curvature (v = sqrt(a_lat * R))."""
    v = []
    for i, p in enumerate(pts):
        lim = vmax_list[i]
        if 3 <= i < len(pts) - 3:
            a, b, c = pts[i - 3], p, pts[i + 3]
            dh = abs((heading(b, c) - heading(a, b) + math.pi) % (2 * math.pi) - math.pi)
            seg = (math.dist(a, b) + math.dist(b, c)) / 2
            if dh > 1e-3:
                r = seg / dh
                lim = min(lim, math.sqrt(A_LAT * r) * 3.6)
        v.append(max(8.0, lim))
    return v


def chain(lanes, nxt, start_id, length_m, prefer=("straight", "left", "right"), win=None, must_turn=None):
    """Follow lane connections from start_id. Returns (lane ids, [(x, y, kph)] in metres)."""
    ids = [start_id]
    total = lanes[start_id]["length_m"]
    turned = must_turn is None
    while total < length_m:
        cons = nxt.get(ids[-1], [])
        best = None
        order = ([must_turn] if not turned else []) + list(prefer)
        for t in order:
            for c in cons:
                if c["turn"] != t or c["to"] in ids:
                    continue
                cand = lanes[c["to"]]
                if win and not all(inside(p, win) for p in cand["points"]):
                    continue
                best = c
                break
            if best:
                break
        if not best:
            break
        turned = turned or best["turn"] == must_turn
        ids.append(best["to"])
        total += lanes[best["to"]]["length_m"]
    pts, vmax = [], []
    for lid in ids:
        lp = [tuple(p) for p in lanes[lid]["points"]]
        rp = resample(lp)
        pts += rp
        vmax += [float(lanes[lid]["speed_kph"])] * len(rp)
    return ids, pts, vmax, turned


def truncate(pts, v, max_m):
    acc = 0.0
    for i in range(1, len(pts)):
        acc += math.dist(pts[i - 1], pts[i])
        if acc > max_m:
            return pts[:i + 1], v[:i + 1]
    return pts, v


def to_spec_path(pts, v, cap=None):
    return [[round(x * M, 1), round(-y * M, 1), round(min(k, cap) if cap else k, 1)] for (x, y), k in zip(pts, v)]


def start_of(pts):
    (x0, y0), (x1, y1) = pts[0], pts[min(3, len(pts) - 1)]
    yaw_enu = math.degrees(math.atan2(y1 - y0, x1 - x0))
    return [round(x0 * M, 1), round(-y0 * M, 1), SPAWN_Z_CM], round(-yaw_enu, 2)


def length(pts):
    return sum(math.dist(a, b) for a, b in zip(pts, pts[1:]))


def total_turn_deg(pts):
    s = 0.0
    for a, b, c in zip(pts, pts[1:], pts[2:]):
        s += (heading(b, c) - heading(a, b) + math.pi) % (2 * math.pi) - math.pi
    return math.degrees(s)


def max_deviation_from_chord(pts):
    (x0, y0), (x1, y1) = pts[0], pts[-1]
    L = math.hypot(x1 - x0, y1 - y0) or 1.0
    return max(abs((x1 - x0) * (y0 - y) - (x0 - x) * (y1 - y0)) / L for x, y in pts)


def tiles_crossed(pts):
    return sorted({(math.floor(x / 128), math.floor(y / 128)) for x, y in pts})


def scenario(name, pts, v, cap=None, shots=(), stop_s=4.0, extra=None, timeout_pad=25.0):
    start, yaw = start_of(pts)
    L = length(pts)
    vavg = max(10.0, sum(v) / len(v) if not cap else min(cap, sum(v) / len(v)))
    s = {"name": name, "start": start, "yaw": yaw, "settle_s": 3.0, "stop_s": stop_s,
         "duration_s": round(L / (vavg / 3.6) * 1.8 + timeout_pad, 1),
         "path": to_spec_path(pts, v, cap), "shots": [{"t": t, "name": n} for t, n in shots],
         "meta": {"length_m": round(L, 1), "tiles": tiles_crossed(pts), "turn_deg": round(total_turn_deg(pts), 1)}}
    if extra:
        s["meta"].update(extra)
    return s


def lab_scenarios(lanes, nxt, roads, lab_info):
    win = LAB_WINDOW_M
    in_win = [l for l in lanes.values() if all(inside(p, win) for p in l["points"])]
    hw = lambda l: roads.get(l["road"], {}).get("highway")
    rb = lambda l: roads.get(l["road"], {}).get("roundabout") in (True, "True")
    out = []

    # --- basic controls through the real input stack (keys), from the GameMode spawn at the PlayerStart
    # Timings fit the SportsCar's performance (measured run_02: 0 -> 130 km/h in 5 s) so the
    # manoeuvres stay on the dual carriageway. "windows" tell vehicle_report.py what to measure.
    out.append({"name": "C1_spawn_keyboard_controls", "use_player_start": True, "settle_s": 4.0, "duration_s": 17.0,
                "keys": [{"key": "W", "t0": 0.0, "t1": 3.0},
                         {"key": "A", "t0": 3.5, "t1": 4.0},          # short left tap (lane change)
                         {"key": "D", "t0": 4.3, "t1": 4.8},          # short right tap (back)
                         {"key": "S", "t0": 5.5, "t1": 8.5},          # brake to rest (~1.2 s), then ~2 s reverse
                         {"key": "W", "t0": 9.5, "t1": 13.0},
                         {"key": "SpaceBar", "t0": 13.0, "t1": 15.5}],  # handbrake while rolling forward
                "shots": [{"t": 2.5, "name": "accelerating"}, {"t": 3.9, "name": "steer_left"},
                          {"t": 8.0, "name": "reversing"}, {"t": 13.5, "name": "handbrake"}],
                "meta": {"start_lane": lab_info["start_lane"],
                         "windows": {"accel": [0.0, 3.0], "left": [3.5, 4.3], "right": [4.3, 5.3],
                                     "brake": [5.5, 8.5], "handbrake": [13.0, 15.5]}}})

    # --- reset after flip (template IA_Reset is bound to BackSpace, read from the live mapping), then drive away
    start_lane = lanes[lab_info["start_lane"]]
    sp = resample([tuple(p) for p in start_lane["points"]])
    st, yaw = start_of(sp)
    out.append({"name": "C2_flip_and_reset", "start": st, "yaw": yaw, "settle_s": 3.0, "duration_s": 13.0,
                "events": [{"t": 0.5, "type": "flip"}],
                "keys": [{"key": "BackSpace", "t0": 5.0, "t1": 5.3}, {"key": "W", "t0": 8.0, "t1": 11.0}],
                "shots": [{"t": 4.5, "name": "flipped"}, {"t": 7.5, "name": "after_reset"}]})

    # --- T1 straight main carriageway: straightest long tertiary chain
    best = None
    for l in in_win:
        if hw(l) != "tertiary" or rb(l):
            continue
        ids, pts, vmax, _ = chain(lanes, nxt, l["id"], 220, prefer=("straight",), win=win)
        L = length(pts)
        if L < 150:
            continue
        dev = max_deviation_from_chord(pts)
        score = L - 20 * dev
        if dev < 6 and (best is None or score > best[0]):
            best = (score, ids, pts, vmax)
    _, ids, pts, vmax = best
    out.append(scenario("T1_straight_main_carriageway", pts, profile(pts, vmax), cap=40,
                        shots=[(4, "cruise")], extra={"lanes": ids}))

    # --- T8 braking on asphalt: same straight, 50 km/h then full brake (stop phase)
    out.append(scenario("T8_braking_on_asphalt", pts, [50.0] * len(pts), stop_s=6.0,
                        shots=[], extra={"lanes": ids, "note": "full brake from cruise at path end"}))

    # --- T9 reversing: from rest 120 m into the straight, hold S (brake at rest = reverse in Chaos), then handbrake
    mid, _ = truncate(pts, pts, 120)
    st, yaw = start_of(mid[-4:])
    out.append({"name": "T9_reversing", "start": st, "yaw": yaw, "settle_s": 3.0, "duration_s": 8.0,
                "keys": [{"key": "S", "t0": 0.0, "t1": 3.5}, {"key": "SpaceBar", "t0": 3.6, "t1": 7.5}],
                "shots": [{"t": 3.0, "name": "reverse"}]})

    # --- C3 E enter/exit (UTricityVehicleEnterExitSubsystem): out at rest, walk away, E out of reach,
    # walk back, in, drive, E while fast (refused), stop, out, in. The walker gets out on the right (+Y),
    # so D walks away from the car and A walks back. Ends in the car so later scenarios still drive.
    out.append({"name": "C3_enter_exit_E", "start": st, "yaw": yaw, "settle_s": 3.0, "duration_s": 18.0,
                "keys": [{"key": "E", "t0": 1.0, "t1": 1.2},
                         {"key": "D", "t0": 2.0, "t1": 3.2},
                         {"key": "E", "t0": 4.0, "t1": 4.2},
                         {"key": "A", "t0": 5.0, "t1": 6.2},
                         {"key": "E", "t0": 7.0, "t1": 7.2},
                         {"key": "W", "t0": 8.0, "t1": 10.0},
                         {"key": "E", "t0": 10.0, "t1": 10.2},
                         {"key": "SpaceBar", "t0": 10.5, "t1": 14.0},
                         {"key": "E", "t0": 15.0, "t1": 15.2},
                         {"key": "E", "t0": 16.0, "t1": 16.2}],
                "shots": [{"t": 1.8, "name": "got_out"}, {"t": 3.3, "name": "walked_away"},
                          {"t": 7.8, "name": "back_in"}, {"t": 15.8, "name": "out_again"}],
                "meta": {"e_presses": [
                    {"t": 1.0, "expect": "on_foot", "what": "get out at rest"},
                    {"t": 4.0, "expect": "on_foot", "what": "E out of reach does nothing"},
                    {"t": 7.0, "expect": "in_car", "what": "get in after walking back"},
                    {"t": 10.0, "expect": "in_car", "what": "E while driving fast is refused"},
                    {"t": 15.0, "expect": "on_foot", "what": "get out after stopping"},
                    {"t": 16.0, "expect": "in_car", "what": "get straight back in"}]}})

    # --- C4 on-screen touch buttons (UTricityTouchControlsSubsystem): real Slate touch events on the
    # buttons, as a phone sends them. Needs the game launched with -TricityTouchControls (run_drive_test.ps1
    # -ExtraArgs); without it the harness notes "no on-screen button" and the checks fail.
    ev = lambda t, kind, key: {"t": t, "type": "touch_%s:%s" % (kind, key)}
    out.append({"name": "C4_touch_buttons", "start": st, "yaw": yaw, "settle_s": 3.0, "duration_s": 18.0,
                "events": [ev(0.5, "down", "W"), ev(3.0, "up", "W"),
                           ev(3.5, "down", "S"), ev(6.5, "up", "S"),
                           ev(7.0, "down", "W"), ev(9.0, "down", "SpaceBar"),     # two fingers at once
                           ev(10.0, "up", "SpaceBar"), ev(10.5, "up", "W"),
                           ev(11.0, "down", "SpaceBar"), ev(14.5, "up", "SpaceBar"),
                           ev(15.5, "down", "E"), ev(15.7, "up", "E"),
                           ev(16.5, "down", "E"), ev(16.7, "up", "E")],
                "shots": [{"t": 2.0, "name": "gas"}, {"t": 9.5, "name": "two_fingers"}, {"t": 16.2, "name": "on_foot"}],
                "meta": {"windows": {"gas": [0.7, 3.0], "brake": [3.7, 6.5], "gas2": [7.2, 10.5], "multi": [9.2, 10.0],
                                     "handbrake": [11.2, 14.5]},
                         "e_presses": [{"t": 15.5, "expect": "on_foot", "what": "GET OUT button"},
                                       {"t": 16.5, "expect": "in_car", "what": "GET IN button"}]}})

    # --- T2 service lane
    svc = sorted((l for l in in_win if hw(l) == "service"), key=lambda l: -l["length_m"])
    ids, pts, vmax, _ = chain(lanes, nxt, svc[0]["id"], 60, win=win)
    pts, vmax = truncate(pts, vmax, 160)
    out.append(scenario("T2_service_lane", pts, profile(pts, vmax), cap=20, shots=[(3, "service")],
                        extra={"lanes": ids}))

    # --- T3 curved road: largest heading change over a single drivable chain
    best = None
    for l in in_win:
        if rb(l) or hw(l) in ("service",):
            continue
        lp = resample([tuple(p) for p in l["points"]])
        if length(lp) < 40:
            continue
        turn = abs(total_turn_deg(lp))
        if best is None or turn > best[0]:
            best = (turn, l)
    ids, pts, vmax, _ = chain(lanes, nxt, best[1]["id"], best[1]["length_m"] + 40, win=win)
    out.append(scenario("T3_curved_road", pts, profile(pts, vmax), cap=30, shots=[(4, "curve")],
                        extra={"lanes": ids}))

    # --- T4 standard junction: a real left turn at a non-roundabout junction
    best = None
    for l in in_win:
        if rb(l) or l["length_m"] < 40 or hw(l) not in ("tertiary", "residential"):
            continue
        ids, pts, vmax, turned = chain(lanes, nxt, l["id"], l["length_m"] + 50, win=win, must_turn="left")
        if not turned or any(rb(lanes[i]) for i in ids) or length(pts) < 80:
            continue
        if best is None or abs(total_turn_deg(pts)) > abs(best[0]):
            best = (total_turn_deg(pts), ids, pts, vmax)
    _, ids, pts, vmax = best
    out.append(scenario("T4_junction_left_turn", pts, profile(pts, vmax), cap=30, shots=[(5, "junction")],
                        extra={"lanes": ids}))

    # --- T5 roundabout entry + exit (left-hand traffic: clockwise circulation)
    best = None
    for l in in_win:
        if rb(l) or l["length_m"] < 30:
            continue
        cons = nxt.get(l["id"], [])
        if not any(rb(lanes[c["to"]]) for c in cons):
            continue
        # BFS through roundabout lanes to any non-roundabout exit that is not the entry road
        frontier = [[l["id"], c["to"]] for c in cons if rb(lanes[c["to"]])]
        found = None
        while frontier and not found:
            nf = []
            for path in frontier:
                for c in nxt.get(path[-1], []):
                    t = lanes[c["to"]]
                    if c["to"] in path:
                        continue
                    if rb(t):
                        if len(path) < 12:
                            nf.append(path + [c["to"]])
                    elif t["road"] != l["road"] and sum(rb(lanes[i]) for i in path) >= 2 \
                            and all(inside(p, win) for p in t["points"]):
                        found = path + [c["to"]]
                        break
                if found:
                    break
            frontier = nf
        if found:
            pts, vmax = [], []
            for lid in found:
                rp = resample([tuple(p) for p in lanes[lid]["points"]])
                pts += rp
                vmax += [float(lanes[lid]["speed_kph"])] * len(rp)
            if best is None or length(pts) > length(best[1]):
                best = (found, pts, vmax)
    ids, pts, vmax = best
    out.append(scenario("T5_roundabout_entry_exit", pts, profile(pts, vmax), cap=25,
                        shots=[(6, "roundabout")], extra={"lanes": ids, "turn_sense": "clockwise expected (LHT)"}))

    # --- T7 kerb and pavement contact: drift 3.5 m toward the left kerb on a kerbed tertiary at 12 km/h
    for l in sorted((l for l in in_win if hw(l) == "tertiary" and l["index"] == 0 and not rb(l)),
                    key=lambda l: -l["length_m"]):
        lp = resample([tuple(p) for p in l["points"]])
        if length(lp) >= 60:
            lp, _ = truncate(lp, lp, 100)
            break
    off = []
    n = len(lp)
    for i, p in enumerate(lp):
        a, b = lp[max(0, i - 1)], lp[min(n - 1, i + 1)]
        h = heading(a, b)
        k = min(1.0, max(0.0, (i - n * 0.25) / (n * 0.35)))         # ramp the offset in over the middle
        d = 3.5 * k                                                  # left of travel = +90 deg
        off.append((p[0] + d * math.cos(h + math.pi / 2), p[1] + d * math.sin(h + math.pi / 2)))
    out.append(scenario("T7_kerb_and_pavement_contact", off, [12.0] * len(off), cap=12, stop_s=3.0,
                        shots=[(8, "kerb")], extra={"lanes": [l["id"]], "lateral_offset_m": 3.5,
                                                    "note": "path deliberately leaves the lane toward the kerb"}))

    # --- T10 road mesh tile boundaries: longest chain inside the window, maximising tiles crossed
    best = None
    for l in in_win:
        if rb(l) or hw(l) not in ("tertiary", "residential"):
            continue
        ids, pts, vmax, _ = chain(lanes, nxt, l["id"], 420, win=win)
        key = (len(tiles_crossed(pts)), length(pts))
        if best is None or key > best[0]:
            best = (key, ids, pts, vmax)
    _, ids, pts, vmax = best
    out.append(scenario("T10_tile_boundaries", pts, profile(pts, vmax), cap=40, shots=[(10, "tiles")],
                        extra={"lanes": ids}))
    return out


def wp_scenarios(lanes, nxt, roads):
    """Master world: long tertiary/primary run crossing many 128 m World Partition cells."""
    hw = lambda l: roads.get(l["road"], {}).get("highway")
    rb = lambda l: roads.get(l["road"], {}).get("roundabout") in (True, "True")
    region = (-1000.0, 1000.0, -1000.0, 1000.0)
    best = None
    for l in lanes.values():
        if rb(l) or hw(l) not in ("tertiary", "primary", "secondary") or not all(inside(p, region, 40) for p in l["points"]):
            continue
        ids, pts, vmax, _ = chain(lanes, nxt, l["id"], 900, win=region)
        key = (len(tiles_crossed(pts)), length(pts))
        if best is None or key > best[0]:
            best = (key, ids, pts, vmax)
    _, ids, pts, vmax = best
    return [scenario("T11_world_partition_cells", pts, profile(pts, vmax), cap=50,
                     shots=[(8, "wp_a"), (25, "wp_b")], extra={"lanes": ids})]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    lanes, nxt, roads = load()
    lab_info = json.loads((HERE / "WorldData" / "vehicle_lab.json").read_text(encoding="utf-8"))
    for name, sc in (("lab", lab_scenarios(lanes, nxt, roads, lab_info)), ("wp", wp_scenarios(lanes, nxt, roads))):
        spec = {"label": name, "out_dir": str((out / name).resolve()).replace("\\", "/"), "warmup_s": 8.0,
                "scenarios": sc}
        (out / "spec_{}.json".format(name)).write_text(json.dumps(spec, indent=1), encoding="utf-8")
        for s in sc:
            print("{:<32} {}".format(s["name"], json.dumps(s.get("meta", {}))[:200]))


if __name__ == "__main__":
    main()

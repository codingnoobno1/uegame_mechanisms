"""EXP-01 harness spec (TricityDriveTest): drives + in-game views for the sector experiment. No keyboard: physical input is blocked.
    python -I exp01_drive_spec.py <out_dir> <label> [--speeds 30,60,100,120] [--views] [--loop] [--uturn]
Paths are Unreal cm [x, y, kph] built from the same frame as the layout (u along Purv Marg, v into the sector).
"""
import argparse
import json
import math
import os
from pathlib import Path

W = Path(__file__).resolve().parents[1]
L = json.loads((W / "WorldData/EXP01" / os.environ.get("EXP01_LAYOUT", "exp01_layout.json")).read_text(encoding="utf-8"))
F = L["frame"]; O, U, V, V0, PL = F["origin_enu"], F["u"], F["v"], F["V0"], F["plane_abc"]
HW_MIN_U = L.get("highway_u_min", -880.0)


def enu(u, v): return (O[0] + u * U[0] + v * V[0], O[1] + u * U[1] + v * V[1])
def uv(e, n): return ((e - O[0]) * U[0] + (n - O[1]) * U[1], (e - O[0]) * V[0] + (n - O[1]) * V[1])
def zp(u, v): return PL[0] + PL[1] * u + PL[2] * v
def ue(e, n, z=None): return [round(e * 100.0, 1), round(-n * 100.0, 1)] + ([round(z * 100.0, 1)] if z is not None else [])


route = json.loads((W / "m35/m35_reverse_route.json").read_text())["waypoints_enu_xyz"]
dense = []
for a, b in zip(route, route[1:]):
    n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 5))
    dense += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n)]
NE = list(reversed(dense))                     # route file runs Sukhna -> 82A; reversed = NE-bound past the sector to Tribune Chowk


def hw_segment(u0, u1):
    """route points (NE-bound order) whose u lies in [u0, u1], as one contiguous run near the sector."""
    idx = [i for i, p in enumerate(NE) if u0 <= uv(*p)[0] <= u1 and abs(uv(*p)[1]) < 120]
    if not idx:
        return []
    i0, i1 = idx[0], idx[-1]
    return NE[i0:i1 + 1]


def thin(pts, step=10.0):
    out = [pts[0]]
    for p in pts[1:]:
        if math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) >= step:
            out.append(p)
    if out[-1] != pts[-1]:
        out.append(pts[-1])
    return out


def path_from(pts_kph):
    return [ue(e, n) + [k] for (e, n, k) in pts_kph]


CHOWK = (4749.0, 6990.0)          # Tribune Chowk roundabout centre (compiled data): cap speed through the roundabout


def corner_caps(pts, base, slow=18.0):
    """slow down 30 m before / 12 m after any heading change > 25 deg."""
    out = []
    cum = [0.0]
    for a, b in zip(pts, pts[1:]):
        cum.append(cum[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    turns = []
    for k in range(1, len(pts) - 1):
        h1 = math.atan2(pts[k][1] - pts[k - 1][1], pts[k][0] - pts[k - 1][0]); h2 = math.atan2(pts[k + 1][1] - pts[k][1], pts[k + 1][0] - pts[k][0])
        if abs(math.degrees((h2 - h1 + math.pi) % (2 * math.pi) - math.pi)) > 25:
            turns.append(cum[k])
    for p, c in zip(pts, cum):
        k = base
        if any(t - 30 <= c <= t + 12 for t in turns):
            k = min(base, slow)
        if math.hypot(p[0] - CHOWK[0], p[1] - CHOWK[1]) < 150.0:
            k = min(k, 35.0)
        out.append((p[0], p[1], k))
    return out


def start_of(pts):
    (e0, n0), (e1, n1) = pts[0], pts[min(3, len(pts) - 1)]
    yaw = -math.degrees(math.atan2(n1 - n0, e1 - e0))            # Unreal yaw (Y = -N)
    return ue(e0, n0, L["player_starts"]["EXP01_Highway"]["z"] + 0.0), yaw


def road_z(e, n):
    u, v = uv(e, n)
    return zp(u, v)


def scenario(name, pts_kph, shots_every=None, est_speed=None):
    pts = [(p[0], p[1]) for p in pts_kph]
    length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
    est = sum(math.hypot(b[0] - a[0], b[1] - a[1]) / (max(8.0, q[2]) / 3.6) for a, b, q in zip(pts, pts[1:], pts_kph[1:])) * 1.35 + 25
    (e0, n0) = pts[0]
    (e1, n1) = pts[min(3, len(pts) - 1)]
    yaw = -math.degrees(math.atan2(n1 - n0, e1 - e0))
    z = None
    # spawn z: harness traces down from above; give a safe height over the local road
    z = max(L["player_starts"]["EXP01_Highway"]["z"], road_z(e0, n0)) + 1.5
    sc = {"name": name, "use_player_start": False, "start": ue(e0, n0, z), "yaw": round(yaw, 2), "settle_s": 6.0,
          "duration_s": round(est, 0), "stop_s": 4.0, "fps_cap": 0, "hide_hud": False, "path": path_from(pts_kph)}
    if shots_every:
        sc["shots"] = [{"t": float(t), "name": "%s_%03ds" % (name, t)} for t in range(4, int(est), shots_every)]
    return sc, round(length, 1)


def loop_points(kph=30.0):
    """highway (NE) -> sector entrance -> spine -> residential road -> side road -> service road -> spine -> highway -> Tribune Chowk."""
    hw_in = hw_segment(-860.0, -28.0)
    P = lambda u, s: enu(u, s + V0)
    seq = [enu(-14.0, -1.0), enu(-5.0, 1.5), P(0.0, -28.0), P(0.0, -10.0), P(0.0, 9.5), P(0.0, 40.0), P(0.0, 109.5), P(0.0, 153.5), P(0.0, 220.5),
           P(-60.0, 220.5), P(-150.0, 220.5), P(-188.5, 220.5), P(-188.5, 153.5), P(-188.5, 109.5), P(-188.5, 60.0), P(-188.5, 9.5),
           P(-120.0, 9.5), P(-40.0, 9.5), P(-6.0, 9.5), P(0.0, 2.0), P(0.0, -12.0), P(0.0, -24.0), enu(6.0, 2.0), enu(18.0, 0.0)]
    hw_out = hw_segment(26.0, 600.0)
    pts = thin(hw_in, 10.0) + seq + thin(hw_out, 10.0)
    dense_pts = []
    for a, b in zip(pts, pts[1:]):
        n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) // 8))
        dense_pts += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n)]
    dense_pts.append(pts[-1])
    return corner_caps(dense_pts, kph, slow=15.0)


def pass_points(kph):
    pts = thin(hw_segment(-860.0, 600.0), 10.0)
    return corner_caps(pts, kph, slow=max(30.0, kph * 0.45))


def uturn_points():
    """enter at 30 km/h, stop in the spine, reverse a little, U-turn via the service road loop, leave, re-enter."""
    P = lambda u, s: enu(u, s + V0)
    hw = thin(hw_segment(-300.0, -28.0), 10.0)
    seq = [enu(-14.0, -1.0), enu(-5.0, 1.5), P(0.0, -28.0), P(0.0, 9.5), P(-40.0, 9.5), P(-120.0, 9.5), P(-188.5, 9.5), P(-188.5, 60.0),
           P(-188.5, 109.5), P(-100.0, 109.5), P(-20.0, 110.5), P(-2.0, 110.5), P(2.5, 105.0), P(2.0, 98.0), P(0.0, 90.0), P(0.0, 40.0), P(0.0, 9.5), P(0.0, -12.0), P(0.0, -24.0),
           enu(6.0, 2.0), enu(18.0, 0.0)]
    hw2 = thin(hw_segment(26.0, 200.0), 10.0)
    pts = hw + seq + hw2
    d = []
    for a, b in zip(pts, pts[1:]):
        n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) // 8))
        d += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(n)]
    d.append(pts[-1])
    return corner_caps(d, 30.0, slow=14.0)


def distance_views(dists):
    """camera 1.6 m above the highway (NE-bound) at the given straight-line distance from the coaching frontage centre."""
    fe, fn = enu(-90.0, V0 + 50.0); fz = zp(-90.0, V0 + 50.0) + 6.0
    views = []
    for d in dists:
        best = min(NE, key=lambda p: abs(math.hypot(p[0] - fe, p[1] - fn) - d) + (0 if uv(*p)[0] < -90 else 1e6))
        got = math.hypot(best[0] - fe, best[1] - fn)
        if abs(got - d) > max(25.0, 0.06 * d):
            views.append({"skip": d, "nearest_available_m": round(got, 1)}); continue
        z = road_z(*best) + 1.6
        views.append({"name": "dist_%04dm" % d, "loc": ue(best[0], best[1], z), "look_at": ue(fe, fn, fz), "fov": 60, "settle_s": 6.0, "measure_s": 5.0,
                      "actual_m": round(got, 1)})
    return views


def pilot_views():
    P = lambda u, s, dz: (lambda e_n: ue(e_n[0], e_n[1], zp(u, s + V0) + dz))(enu(u, s + V0))
    return [
        {"name": "pilot_coaching_frontage", "loc": P(-75.0, 22.0, 1.7), "look_at": P(-62.0, 44.0, 5.5), "fov": 70},
        {"name": "pilot_coaching_verandah", "loc": P(-90.0, 41.5, 1.7), "look_at": P(-50.0, 44.5, 2.5), "fov": 75},
        {"name": "pilot_electronics_row", "loc": P(60.0, 95.0, 1.7), "look_at": P(85.0, 76.0, 5.0), "fov": 70},
        {"name": "pilot_residential_street", "loc": P(-180.0, 220.5, 1.7), "look_at": P(-40.0, 220.5, 3.0), "fov": 65},
        {"name": "pilot_houses_front", "loc": P(-150.0, 152.0, 1.7), "look_at": P(-115.0, 170.0, 4.0), "fov": 70},
        {"name": "pilot_houses_front_b", "loc": P(-60.0, 152.0, 1.7), "look_at": P(-30.0, 170.0, 4.0), "fov": 70},
        {"name": "pilot_entrance", "loc": P(0.0, -38.0, 1.7), "look_at": P(0.0, 60.0, 4.0), "fov": 70},
        {"name": "pilot_aerial", "loc": P(-420.0, -290.0, 260.0), "look_at": P(0.0, 200.0, 0.0), "fov": 60},
    ]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out_dir"); ap.add_argument("label")
    ap.add_argument("--speeds", default="")
    ap.add_argument("--views", action="store_true"); ap.add_argument("--loop", action="store_true"); ap.add_argument("--uturn", action="store_true")
    ap.add_argument("--dists", default="2000,1000,800,600,400,250,100,10")
    a = ap.parse_args()
    scen, meta = [], {}
    if a.loop:
        sc, ln = scenario("enter_loop_30", loop_points(30.0), shots_every=12); scen.append(sc); meta["enter_loop_30_m"] = ln
    for s in [float(x) for x in a.speeds.split(",") if x]:
        sc, ln = scenario("pass_%03d" % int(s), pass_points(s), shots_every=10); scen.append(sc); meta["pass_%03d_m" % int(s)] = ln
    if a.uturn:
        sc, ln = scenario("uturn_reenter", uturn_points(), shots_every=15); scen.append(sc); meta["uturn_m"] = ln
    spec = {"label": a.label, "warmup_s": 20.0, "block_physical_input": True, "out_dir": os.path.join(a.out_dir, "out").replace("\\", "/"),
            "scenarios": scen, "meta": meta}
    if a.views:
        if scen:
            raise SystemExit("views run in a probe-only session; generate drives and views as separate specs")
        spec["probe_only"] = True                      # TricityDriveTest runs views only in probe mode (no scenarios)
        dv = distance_views([int(x) for x in a.dists.split(",") if x])
        spec["views"] = [v for v in dv if "name" in v] + pilot_views()
        meta["skipped_distances"] = [v for v in dv if "skip" in v]
    os.makedirs(a.out_dir, exist_ok=True)
    (Path(a.out_dir) / "spec.json").write_text(json.dumps(spec, indent=1), encoding="utf-8")
    print(json.dumps({"scenarios": [s["name"] for s in scen], "views": [v["name"] for v in spec.get("views", [])], "meta": meta}))


if __name__ == "__main__":
    main()

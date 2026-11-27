"""Camera-view specs for the in-game PG tests (UTricityDriveTestSubsystem "views" mode, probe_only).

  python pg_views.py <run_dir>     -> spec_hero.json, spec_scale_010.json, spec_scale_050.json, spec_scale_100.json
Camera settings are identical for every distance view (FOV 60, eye height 1.7 m, aimed at the facade centre), so the
screenshots and numbers are comparable. Units in the spec: centimetres.
"""
import json
import os
import sys

CM = 100.0
B = (1.0, 5.0)
F1 = 3.55


def v(name, cam, look, fov=60.0, settle=5.0, measure=3.0):
    return {"name": name, "loc": [c * CM for c in cam], "look_at": [c * CM for c in look], "fov": fov,
            "settle_s": settle, "measure_s": measure}


def hero_views():
    out = []
    for d in (5, 25, 50, 100, 200, 500, 1000):
        out.append(v("distance_%04dm" % d, (5.6, 5.0 - d, 1.7), (5.6, 12.0, 5.5), 60.0, settle=6.0))
    clay = [
        ("front_elevation", (5.0, -48.0, 6.5), (5.0, 8.0, 6.5), 28),
        ("rear_elevation", (5.0, 70.0, 7.5), (5.0, 15.0, 6.5), 28),
        ("left_elevation", (-42.0, 12.0, 6.5), (2.0, 12.0, 6.5), 34),
        ("right_elevation", (52.0, 12.0, 6.5), (8.0, 12.0, 6.5), 34),
        ("rooftop", (9.6, 2.0, 18.5), (3.5, 14.0, 9.8), 62),
        ("aerial_three_quarter", (-17.0, -20.0, 23.0), (5.0, 11.0, 4.0), 45),
        ("street_with_figures", (8.6, -9.0, 1.7), (4.0, 6.0, 3.0), 70),
        ("ground_floor_interior", (B[0] + 4.3, B[1] + 0.9, 0.45 + 1.6), (B[0] + 5.6, B[1] + 8.5, 0.45 + 0.9), 82),
        ("typical_bedroom", (B[0] + 2.85, B[1] + 0.55, F1 + 1.65), (B[0] + 0.9, B[1] + 3.6, F1 + 0.6), 88),
        ("bathroom", (B[0] + 5.05, B[1] + 4.75, F1 + 1.7), (B[0] + 7.7, B[1] + 6.3, F1 + 0.8), 92),
        ("staircase", (B[0] + 3.0, B[1] + 8.8, F1 + 1.75 + 1.55), (B[0] + 0.8, B[1] + 5.6, F1 + 0.6), 84),
        ("corridor", (B[0] + 4.0, B[1] + 0.6, F1 + 1.6), (B[0] + 4.0, B[1] + 13.5, F1 + 1.2), 74),
        ("balcony", (B[0] + 0.4, B[1] - 0.55, F1 + 1.6), (B[0] + 7.6, B[1] - 0.45, F1 + 0.9), 80),
        ("return_far_unload_check", (5.6, -995.0, 1.7), (5.6, 12.0, 5.5), 60),
    ]
    for (n, c, l, f) in clay:
        out.append(v(n, c, l, f, settle=6.0))
    return out


def scale_views(n):
    rows = (n + 9) // 10
    depth = ((rows + 1) // 2) * 52.0
    return [v("street_level", (2.0, -9.0, 1.7), (45.0, 20.0, 4.0), 70.0),
            v("street_down_row", (-8.0, -6.0, 1.7), (100.0, -2.0, 5.0), 60.0),
            v("aerial_overview", (-40.0, -60.0, 70.0), (50.0, depth / 2, 0.0), 60.0),
            v("far_1km", (50.0, -1000.0, 1.7), (50.0, depth / 2, 5.0), 60.0),
            v("far_500m", (50.0, -500.0, 1.7), (50.0, depth / 2, 5.0), 60.0)]


def spec(label, out_dir, views):
    return {"label": label, "out_dir": out_dir.replace("\\", "/"), "warmup_s": 10.0, "probe_only": True,
            "block_physical_input": True, "lod_mesh_prefix": "SM_PG", "views": views, "scenarios": []}


def main(run_dir):
    os.makedirs(run_dir, exist_ok=True)
    out = {"hero": spec("pg_hero", os.path.join(run_dir, "hero"), hero_views())}
    for n in (10, 50, 100):
        out["scale_%03d" % n] = spec("pg_scale_%03d" % n, os.path.join(run_dir, "scale_%03d" % n), scale_views(n))
    for k, s in out.items():
        with open(os.path.join(run_dir, "spec_%s.json" % k), "w", encoding="utf-8") as f:
            json.dump(s, f, indent=1)
    print("wrote", ", ".join(out))


if __name__ == "__main__":
    main(sys.argv[1])

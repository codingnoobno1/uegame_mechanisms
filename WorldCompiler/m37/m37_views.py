"""M3.7 camera plan (offline): evidence views derived from the compiled V4 window + M3.7 terrain (no hand-placed cameras).
    python -I m37/m37_views.py <config> [segment]   -> WorldData/M37/<config>/views.json
Each view: name, camera/look-at (Unreal cm), fov, lighting preset. Presets are applied by capture_m37_ue.py in the editor (sun angle,
sky light, MPC time/wetness, manual exposure) - an editor approximation of the environment director, labelled as such in the evidence.
"""
import json
import math
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import m37_world as W  # noqa: E402
from m37_vegetation import Field  # noqa: E402
from tricity.road_v4.section import build_section  # noqa: E402


def main(name, seg=None):
    cfg = W.load_cfg(name)
    seg = seg or cfg["segments"][-1]
    wd = cfg["wd"]
    crop = W.crop_of(cfg)
    tman = json.loads((wd / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))
    vx, vy, sp = tman["vertices_x"], tman["vertices_y"], tman["spacing_m"]
    hm = (np.frombuffer((wd / "terrain/heightmap_u16.r16").read_bytes(), dtype="<u2").reshape(vy, vx).astype(np.float64) - 32768.0) / 64.0
    Zl = Field(hm, crop["x0"], crop["y1"], sp)
    R = np.load(wd / "terrain/analysis_rasters.npz")
    S = np.where(np.isfinite(R["S"]), R["S"], -1e3).astype(np.float64)
    Fs = Field(S, crop["x0"], crop["y1"], W.RES)

    def ground(x, y):
        s = float(Fs(np.array([x]), np.array([y]), order=0)[0])
        g = float(Zl(np.array([x]), np.array([y]))[0])
        return max(s, g)
    lanes = {l["lane_id"][-4:]: l for l in json.loads((W.V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"]}
    A0, A1 = lanes["A_K0"]["centreline"], lanes["A_K1"]["centreline"]
    sec = build_section("CHD_V2_BOULEVARD", 2, 3.5, 2.5)
    t_k0 = (sec.lane_edges_t[1] + sec.lane_edges_t[2]) / 2            # kerbside lane centre (t from the median kerb face)
    t_fp = (sec.footpath_t[0] + sec.footpath_t[1]) / 2
    t_verge = sec.footpath_t[1] + 1.5

    def frame(cl, k):
        a, b = cl[max(0, k - 1)], cl[min(len(cl) - 1, k + 1)]
        tx, ty = b[0] - a[0], b[1] - a[1]; L = math.hypot(tx, ty)
        tx, ty = tx / L, ty / L
        return cl[k], (tx, ty), (-ty, tx)            # left normal = outer edge side for A (left-hand traffic)

    def P(cl, k, along, left, up, use_ground=True):
        p, t, n = frame(cl, k)
        x, y = p[0] + t[0] * along + n[0] * left, p[1] + t[1] * along + n[1] * left
        z = (ground(x, y) if use_ground else p[2]) + up
        return [x, y, z]
    n = len(A0)
    k1, k2 = n // 4, n // 2
    out = []

    def add(nm, cam, look, fov, preset="midday"):
        out.append({"name": nm, "loc": [cam[0] * 100, -cam[1] * 100, cam[2] * 100], "look_at": [look[0] * 100, -look[1] * 100, look[2] * 100],
                    "fov": fov, "preset": preset})
    off_fp, off_v = t_fp - t_k0, t_verge - t_k0
    add("01_driver_eye", P(A0, k1, 0, 0, 1.25), P(A0, k1, 80, -0.8, 1.0), 70)
    add("02_third_person_vehicle", P(A0, k1, -7.5, 0, 2.9), P(A0, k1, 12, 0, 0.8), 75)
    add("03_pedestrian_footpath", P(A0, k2, 0, off_fp, 1.65), P(A0, k2, 35, off_fp - 1.2, 1.2), 75)
    add("04_grass_closeup", P(A0, k2, 0, off_v + 1.0, 0.55), P(A0, k2, 6, off_v + 0.2, 0.0), 65)
    add("05_asphalt_closeup", P(A0, k2, 0, 0.3, 1.1), P(A0, k2, 4, -0.6, 0.0), 60)
    add("06_gutter_footpath", P(A0, k2, 0, 1.6, 1.05), P(A0, k2, 5, off_fp - 0.6, 0.0), 60)
    add("07_median", P(A1, k2, 0, -1.2, 1.3), P(A1, k2, 30, -4.0, 0.6), 65)
    add("08_roadside_buildings", P(A0, k2, 0, off_fp, 1.7), P(A0, k2, 25, off_fp + 45, 6.0), 70)
    add("09_elevated_30m", P(A0, k1, -30, 25, 30), P(A0, k2, 20, -6, 0), 60)
    add("10_top_down", P(A0, k2, 0, -6, 300), P(A0, k2, 0.3, -6, 0), 25)
    add("11_long_distance", P(A0, 2, -10, 0.5, 1.6), P(A0, n - 3, 60, -1.5, 1.0), 50)
    add("12_landscape_transition", P(A0, k2, 0, off_v + 0.5, 1.7), P(A0, k2, 40, off_v + 60, 0.0), 70)
    add("13_seam_v3_v4", P(A0, 0, -25, 0, 1.4), P(A0, 3, 15, -0.5, 0.2), 65)
    add("14_night_driver", P(A0, k1, 0, 0, 1.25), P(A0, k1, 80, -0.8, 1.0), 70, "night")
    add("15_wet_driver", P(A0, k1, 0, 0, 1.25), P(A0, k1, 80, -0.8, 1.0), 70, "wet")
    add("16_morning_driver", P(A0, k1, 0, 0, 1.25), P(A0, k1, 80, -0.8, 1.0), 70, "morning")
    add("17_afternoon_driver", P(A0, k1, 0, 0, 1.25), P(A0, k1, 80, -0.8, 1.0), 70, "afternoon")
    add("18_sunset_driver", P(A0, k1, 0, 0, 1.25), P(A0, k1, 80, -0.8, 1.0), 70, "sunset")
    add("19_night_median_lamps", P(A1, k2, -20, -1.0, 2.0), P(A1, k2, 40, -3.0, 4.0), 70, "night")
    add("20_aerial_corridor", P(A0, 0, -160, 60, 110), P(A0, n - 1, 120, -10, 0), 55)
    add("21_window_end_approach", P(A0, n - 1, -60, 0, 1.25), P(A0, n - 1, 80, -0.8, 1.0), 70)
    doc = {"config": name, "segment": seg, "views": out}
    (wd / "views.json").write_text(json.dumps(doc, indent=1), encoding="utf-8")
    print("views:", len(out))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)

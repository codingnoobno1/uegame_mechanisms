"""Unit tests for Roads V2 3D migration & Building Foundation grading (M2)."""
import math
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tricity import road_geometry as rg  # noqa: E402
from tricity import roads_3d as r3  # noqa: E402
from tricity import terrain_compiler as tc  # noqa: E402
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402


def _make_road(rid, nodes, pts, highway="tertiary", width=7.5, lanes=2):
    return {
        "id": rid, "kind": "road", "highway": highway, "name": None,
        "lanes": lanes, "width_m": width, "oneway": False, "roundabout": False,
        "bridge": False, "layer": 0, "driving_side": "left", "status": "open",
        "nodes": nodes, "points": [list(p) for p in pts], "estimated": [],
    }


class TestRoads3DAndFoundations(unittest.TestCase):
    def test_catmull_rom_backward_compat_and_3d_subdivision(self):
        # Existing 2D flat behavior MUST stay unchanged
        self.assertEqual(rg.catmull_rom([(0, 0), (50, 0), (100, 0)]), [(0, 0), (50, 0), (100, 0)])
        # 3D mode subdivides straight spans <= 4.0 m
        sub = rg.catmull_rom([(0, 0), (100, 0)], max_straight_step=4.0)
        steps = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(sub, sub[1:])]
        self.assertLessEqual(max(steps), 4.01)
        self.assertGreaterEqual(len(sub), 26)

    def test_sloped_t_junction_continuity_and_under_asphalt_clearance(self):
        # 127 x 127 grid spanning x in [-63, 63], y in [-63, 63], smooth 5% hill rising East
        xs = np.linspace(-63.0, 63.0, 127, dtype=np.float32)
        ys = np.linspace(63.0, -63.0, 127, dtype=np.float32)
        gx, gy = np.meshgrid(xs, ys)
        dem = (0.05 * gx + 0.02 * gy + 0.5 * np.sin(gx * 0.08)).astype(np.float32)
        pb = TerrainElevationProvider.from_numpy(dem, x_min=-63.0, y_max=63.0, spacing_m=1.0)
        keep = lambda p: -60.0 <= p[0] <= 60.0 and -60.0 <= p[1] <= 60.0  # noqa: E731

        roads = [
            _make_road("ew", [1, 2, 3], [(-55, 0), (0, 0), (55, 0)]),
            _make_road("s", [4, 2], [(0, -55), (0, 0)]),
        ]
        solved = r3.solve_road_profiles(roads, pb, pb, keep)
        dem_graded, _, _ = tc.grade_road_corridors(
            dem, solved["corridors"], solved["junction_disks"], solved["bridge_spans"],
            x_min=-63.0, y_max=63.0, spacing_m=1.0,
        )
        pf = TerrainElevationProvider.from_numpy(dem_graded, x_min=-63.0, y_max=63.0, spacing_m=1.0)
        export, lanes_3d, conns_3d, stats = r3.emit_road_meshes_3d(roads, solved, pf, 128, keep)

        # Stable lane IDs must match flat Roads V2 identically
        _, lanes_2d, _, _ = rg.build(roads, 128, keep)
        self.assertEqual(sorted(l["id"] for l in lanes_3d), sorted(l["id"] for l in lanes_2d))
        self.assertTrue(all(len(p) == 3 for l in lanes_3d for p in l["points"]))
        self.assertLessEqual(stats["max_grade"], 0.085)
        self.assertLess(stats["max_junction_seam_m"], 0.001)

        # Every asphalt triangle centroid must sit cleanly above the quantized Landscape (>= +1.5 cm)
        min_clear = 1e9
        for tile in export.values():
            m = tile.get("asphalt")
            if not m:
                continue
            ox, oy = m["origin"]
            for t in m["t"]:
                cx = (m["v"][t[0]][0] + m["v"][t[1]][0] + m["v"][t[2]][0]) / 3.0 + ox
                cy = (m["v"][t[0]][1] + m["v"][t[1]][1] + m["v"][t[2]][1]) / 3.0 + oy
                cz = (m["v"][t[0]][2] + m["v"][t[1]][2] + m["v"][t[2]][2]) / 3.0
                min_clear = min(min_clear, cz - pf.quantized_height_m(cx, cy))
        self.assertGreaterEqual(min_clear, 0.015, f"Terrain poked near/through asphalt: {min_clear}")

    def test_bridge_preserves_carved_channel_and_soffit_clearance(self):
        # 127 x 127 flat terrain at 0.0 m with carved N-S river along x = 0 (bed at -3.0 m, water at -1.2 m)
        xs = np.linspace(-63.0, 63.0, 127, dtype=np.float32)
        ys = np.linspace(63.0, -63.0, 127, dtype=np.float32)
        gx, _ = np.meshgrid(xs, ys)
        base = np.zeros_like(gx, dtype=np.float32)
        carved = np.where(np.abs(gx) <= 7.0, -3.0 + 1.8 * (gx / 7.0) ** 2, 0.0).astype(np.float32)
        pb = TerrainElevationProvider.from_numpy(base, -63.0, 63.0, 1.0)
        ph = TerrainElevationProvider.from_numpy(carved, -63.0, 63.0, 1.0)
        keep = lambda p: -60.0 <= p[0] <= 60.0 and -60.0 <= p[1] <= 60.0  # noqa: E731

        roads = [_make_road("br_rd", [1, 2], [(-55, 0), (55, 0)], highway="residential", width=6.0)]
        xing = [{
            "id": "xing_test", "waterbody_id": "wb_test", "road_osm_id": "br_rd",
            "crossing_type": "bridge", "at_local_m": (0.0, 0.0),
            "z_water_m": -1.2, "z_bed_m": -3.0, "span_length_m": 22.0,
            "min_soffit_clearance_m": 2.2, "top_width_m": 14.0,
        }]
        solved = r3.solve_road_profiles(roads, pb, ph, keep, crossings_internal=xing)
        dem_graded, _, _ = tc.grade_road_corridors(
            carved, solved["corridors"], solved["junction_disks"], solved["bridge_spans"],
            -63.0, 63.0, 1.0,
        )
        pf = TerrainElevationProvider.from_numpy(dem_graded, -63.0, 63.0, 1.0)
        export, _, _, stats = r3.emit_road_meshes_3d(roads, solved, pf, 128, keep)

        # Riverbed directly beneath the bridge MUST remain carved (<= -2.5 m), NOT filled by road grading!
        self.assertLessEqual(pf.height_m(0.0, 0.0), -2.5)
        self.assertEqual(stats["bridges"], 1)
        # Bridge deck, parapets, and piers must all be emitted
        all_layers = {k for tile in export.values() for k in tile}
        self.assertTrue({"bridge_deck", "bridge_parapet", "bridge_pier"}.issubset(all_layers))
        # Deck soffit must clear water (-1.2 m) by >= 2.2 m -> deck top >= +1.65 m
        e = solved["active_edges"][0]
        mid_z = max(p[2] for p in e["pts_xyz"] if abs(p[0]) < 5.0)
        self.assertGreaterEqual(mid_z - r3.BRIDGE_DECK_THICKNESS_M - (-1.2), 2.19)

    def test_building_foundations_tiers_and_grounding(self):
        # Sloped terrain z = 0.15 * x (15% slope)
        xs = np.linspace(-30.0, 30.0, 61, dtype=np.float32)
        ys = np.linspace(30.0, -30.0, 61, dtype=np.float32)
        gx, _ = np.meshgrid(xs, ys)
        dem = (0.15 * gx).astype(np.float32)
        # 10x10 m house on 15% slope -> delta_h = 1.5 m -> Tier B
        b = {
            "id": "b1", "area_m2": 100.0, "centroid": [0.0, 0.0],
            "footprint": [(-5.0, -5.0), (5.0, -5.0), (5.0, 5.0), (-5.0, 5.0)],
            "override": None, "road_conflict": None,
        }
        graded, b3s, _ = tc.grade_building_foundations(dem, [b], -30.0, 30.0, 1.0)
        f = b3s[0]["foundation"]
        self.assertEqual(f["tier"], "B")
        # Plinth bottom must sit >= 0.4 m below lowest terrain corner (zero floating corners!)
        self.assertLessEqual(f["z_plinth_bottom_m"], f["terrain_z_min_m"] - 0.4)
        self.assertGreater(f["z_floor_m"], f["z_pad_m"])
        # Graded center pad should be flat near z_pad
        pf = TerrainElevationProvider.from_numpy(graded, -30.0, 30.0, 1.0)
        self.assertAlmostEqual(pf.height_m(0.0, 0.0), f["z_pad_m"], places=2)


if __name__ == "__main__":
    unittest.main()

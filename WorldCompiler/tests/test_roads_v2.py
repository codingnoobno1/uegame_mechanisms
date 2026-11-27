"""Roads v2 geometry tests on hand-built road graphs (no network)."""
import json
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tricity import road_geometry as rg  # noqa: E402

KEEP_ALL = lambda p: True  # noqa: E731


def road(rid, nodes, points, highway="tertiary", lanes=2, width=7.5, oneway=False, roundabout=False):
    return {"id": rid, "kind": "road", "highway": highway, "name": None, "lanes": lanes, "width_m": width,
            "oneway": oneway, "roundabout": roundabout, "nodes": nodes, "points": [list(p) for p in points]}


def tri_area(v, t):
    a, b, c = v[t[0]], v[t[1]], v[t[2]]
    return abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2


def layer_tris(export, layer):
    """All triangles of a layer in absolute local metres."""
    out = []
    for tile in export.values():
        m = tile.get(layer)
        if not m:
            continue
        ox, oy = m["origin"]
        for t in m["t"]:
            out.append([(m["v"][i][0] + ox, m["v"][i][1] + oy, m["v"][i][2]) for i in t])
    return out


def inside_tri(p, tri):
    (x1, y1, _), (x2, y2, _), (x3, y3, _) = tri
    d = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3)
    a = ((y2 - y3) * (p[0] - x3) + (x3 - x2) * (p[1] - y3)) / d
    b = ((y3 - y1) * (p[0] - x3) + (x1 - x3) * (p[1] - y3)) / d
    return a >= 1e-6 and b >= 1e-6 and 1 - a - b >= 1e-6


class TestSplines(unittest.TestCase):
    def test_passes_through_surveyed_nodes(self):
        pts = [(0, 0), (40, 5), (80, 30), (100, 70)]
        out = rg.catmull_rom(pts)
        for p in pts:
            self.assertIn(p, out)
        self.assertGreater(len(out), len(pts))      # curve was subdivided
        steps = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(out, out[1:])]
        self.assertLessEqual(max(steps), rg.SPLINE_STEP_M + 0.5)

    def test_straight_road_not_subdivided(self):
        self.assertEqual(rg.catmull_rom([(0, 0), (50, 0), (100, 0)]), [(0, 0), (50, 0), (100, 0)])

    def test_offset_left_is_positive(self):
        self.assertEqual(rg.offset_polyline([(0, 0), (10, 0)], 2.0), [(0, 2.0), (10, 2.0)])


class TestLeftHandTraffic(unittest.TestCase):
    def setUp(self):
        self.export, self.lanes, self.conns, self.stats = rg.build(
            [road("r1", [1, 2], [(0, 0), (100, 0)])], 128, KEEP_ALL)

    def test_forward_lane_on_left(self):
        lanes = {l["id"]: l for l in self.lanes}
        f0 = lanes["r1:1-2:f0"]
        b0 = lanes["r1:1-2:b0"]
        self.assertTrue(all(p[1] > 0 for p in f0["points"]))          # eastbound keeps left = north
        self.assertTrue(all(p[1] < 0 for p in b0["points"]))          # westbound keeps left = south
        self.assertGreater(f0["points"][-1][0], f0["points"][0][0])    # travels east
        self.assertLess(b0["points"][-1][0], b0["points"][0][0])       # travels west

    def test_markings_above_asphalt(self):
        zs = {layer: {round(p[2], 3) for t in layer_tris(self.export, layer) for p in t}
              for layer in ("asphalt", "marking")}
        self.assertGreater(min(zs["marking"]), max(zs["asphalt"]))

    def test_centre_line_is_dashed(self):
        marks = layer_tris(self.export, "marking")
        on_centre = [t for t in marks if all(abs(p[1]) < 0.2 for p in t)]
        xs = sorted({round(p[0], 1) for t in on_centre for p in t})
        self.assertTrue(on_centre)
        # sample 1 cm off-centre so points never sit exactly on a quad's diagonal
        covered = sum(1 for x in range(0, 100) if any(inside_tri((x + 0.5, 0.01), t) for t in on_centre))
        self.assertTrue(30 <= covered <= 50, covered)                 # ~3 m dash / 7.5 m period


class TestJunction(unittest.TestCase):
    """T-junction at node 2 (0,0): through road west-east, stem from the south."""

    def setUp(self):
        self.roads = [road("ew", [1, 2, 3], [(-100, 0), (0, 0), (100, 0)]),
                      road("s", [4, 2], [(0, -100), (0, 0)])]
        self.export, self.lanes, self.conns, self.stats = rg.build(self.roads, 128, KEEP_ALL)

    def test_one_junction_patch(self):
        self.assertEqual(self.stats["junctions"], 1)
        self.assertEqual(self.stats["edges"], 3)

    def test_carriageways_do_not_overlap(self):
        tris = layer_tris(self.export, "asphalt")
        overlaps = covered = 0
        for x in range(-30, 31, 1):
            for y in range(-30, 31, 1):
                n = sum(1 for t in tris if inside_tri((x + 0.37, y + 0.29), t))
                covered += n > 0
                overlaps += n > 1
        self.assertGreater(covered, 100)
        self.assertLessEqual(overlaps / covered, 0.01)

    def test_asphalt_continuous_across_tile_edge(self):
        # through road spans tiles -1 and 0 in x; total area must match length x width (+ patch)
        area = self.stats["area_m2"]["asphalt"]
        expected = 200 * 7.5 + 96.25 * 7.5            # ~ through road + trimmed stem
        self.assertLess(abs(area - expected) / expected, 0.05)
        tiles_x = {tid.split("_")[1] for tid in self.export}
        self.assertEqual(tiles_x, {"m0001", "p0000"})

    def test_stop_line_on_inbound_half_only(self):
        # stem travels north into the junction: inbound (forward) lanes are on its LEFT = west (x < 0)
        marks = layer_tris(self.export, "marking")
        stop = [t for t in marks if all(-6.5 < p[1] < -4.0 for p in t) and all(abs(p[0]) < 4.0 for p in t)
                and max(p[0] for p in t) - min(p[0] for p in t) > 1.0]
        self.assertTrue(stop)
        self.assertTrue(all(max(p[0] for p in t) <= 0.05 for t in stop))

    def test_lane_connections(self):
        froms = {(c["from"], c["to"]): c for c in self.conns}
        self.assertFalse(any(c["from"].rsplit(":", 1)[0] == c["to"].rsplit(":", 1)[0] for c in self.conns))
        # northbound stem turning: west is a LEFT turn, east is a RIGHT turn (left-hand traffic)
        turns = {c["turn"] for c in self.conns if c["from"] == "s:4-2:f0"}
        self.assertEqual(turns, {"left", "right"})

    def test_kerbs_only_on_long_arterials(self):
        self.assertEqual(self.stats["kerbed_edges"], 3)
        ex, _, _, st = rg.build([road("lk", [1, 2], [(0, 0), (100, 0)], highway="tertiary_link")], 128, KEEP_ALL)
        self.assertEqual(st.get("kerbed_edges", 0), 0)

    def test_deterministic(self):
        again = rg.build(self.roads, 128, KEEP_ALL)
        self.assertEqual(json.dumps(again[0], sort_keys=True), json.dumps(self.export, sort_keys=True))
        self.assertEqual(again[1], self.lanes)


class TestRoundabout(unittest.TestCase):
    def test_roundabout_has_give_way_not_stop(self):
        ring = [(30 * math.cos(a * math.pi / 4), 30 * math.sin(a * math.pi / 4)) for a in range(8)]
        roads = [road("ring", [10 + i for i in range(8)] + [10], ring + [ring[0]], oneway=True, lanes=1,
                      width=6.0, roundabout=True),
                 road("app", [99, 10], [(130, 0), ring[0]])]
        _, _, _, st = rg.build(roads, 128, KEEP_ALL)
        self.assertEqual(st.get("stop_lines", 0), 0)
        self.assertEqual(st["give_way_lines"], 1)


class TestConflicts(unittest.TestCase):
    def test_building_on_carriageway_flagged(self):
        r = [road("r", [1, 2], [(0, 0), (100, 0)])]
        b = [{"id": "on", "centroid": [50, 1]}, {"id": "off", "centroid": [50, 20]}]
        self.assertEqual(rg.carriageway_conflicts(b, r), {"on": "r"})


if __name__ == "__main__":
    unittest.main()

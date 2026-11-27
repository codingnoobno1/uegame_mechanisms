"""Pipeline tests on a tiny synthetic dataset (no network) + the real region if present."""
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tricity import generate_buildings, generate_roads, geom  # noqa: E402
from tricity.geo import WorldFrame  # noqa: E402
from tricity.validate_geodata import GeoData  # noqa: E402

FRAME = WorldFrame(30.641744, 76.738906)


def lonlat(x, y):
    lon, lat, _ = FRAME.to_geo(x, y)
    return {"lon": lon, "lat": lat}


def fixture(tmp):
    """A road crossing the 128 m tile edge, a house, a duplicate of it,
    a PG with no height, and a self-intersecting (bow-tie) polygon."""
    nodes = {1: (-200, 10), 2: (0, 10), 3: (200, 10), 4: (300, 10),
             10: (20, 20), 11: (30, 20), 12: (30, 30), 13: (20, 30),
             20: (20.1, 20), 21: (30.1, 20), 22: (30.1, 30), 23: (20.1, 30),
             30: (50, 50), 31: (70, 50), 32: (70, 80), 33: (50, 80),
             40: (100, 100), 41: (110, 110), 42: (110, 100), 43: (100, 110)}
    els = [{"type": "node", "id": i, **lonlat(*p)} for i, p in nodes.items()]
    els += [
        {"type": "way", "id": 100, "nodes": [1, 2, 3, 4], "tags": {"highway": "residential", "name": "Test Rd"}},
        {"type": "way", "id": 200, "nodes": [10, 11, 12, 13, 10], "tags": {"building": "house"}},
        {"type": "way", "id": 201, "nodes": [20, 21, 22, 23, 20], "tags": {"building": "house"}},
        {"type": "way", "id": 300, "nodes": [30, 31, 32, 33, 30], "tags": {"building": "yes", "name": "Sharma PG for Boys"}},
        {"type": "way", "id": 400, "nodes": [40, 41, 42, 43, 40], "tags": {"building": "yes"}},
    ]
    p = Path(tmp) / "osm.json"
    p.write_text(json.dumps({"elements": els}), encoding="utf-8")
    return p


class TestPipeline(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.data = GeoData(fixture(self.tmp), FRAME)
        self.keep = lambda p: abs(p[0]) <= 1000 and abs(p[1]) <= 1000

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def test_corrupted_dataset_raises(self):
        bad = Path(self.tmp) / "bad.json"
        bad.write_text("{not json", encoding="utf-8")
        with self.assertRaises(ValueError):
            GeoData(bad, FRAME)

    def test_buildings_deterministic(self):
        a = generate_buildings.generate(self.data, self.keep, [])
        b = generate_buildings.generate(GeoData(Path(self.tmp) / "osm.json", FRAME), self.keep, [])
        self.assertEqual(json.dumps(a, sort_keys=True), json.dumps(b, sort_keys=True))

    def test_pg_classified_and_estimates_flagged(self):
        bs = {b["id"]: b for b in generate_buildings.generate(self.data, self.keep, [])}
        pg = bs["osm_way_300"]
        self.assertEqual(pg["class"], "pg")
        self.assertIn("height", pg["estimated"])
        self.assertTrue(3 <= pg["levels"] <= 5)

    def test_self_intersection_repaired(self):
        bs = {b["id"]: b for b in generate_buildings.generate(self.data, self.keep, [])}
        self.assertEqual(bs["osm_way_400"]["geometry_status"], "repaired_convex_hull")
        self.assertEqual(self.data.report["polygons_repaired"], 1)

    def test_duplicate_detection(self):
        bs = generate_buildings.generate(self.data, self.keep, [])
        self.assertIn(("osm_way_200", "osm_way_201"), generate_buildings.duplicates(bs))

    def test_override_suppresses_building(self):
        ov = [(lambda fid, c: fid == "osm_way_300", {"zone": "test"})]
        bs = {b["id"]: b for b in generate_buildings.generate(self.data, self.keep, ov)}
        self.assertEqual(bs["osm_way_300"]["override"], {"zone": "test"})

    def test_road_crosses_tile_edge_without_gap(self):
        roads, segs, _ = generate_roads.generate(self.data, self.keep)
        self.assertEqual(len(roads), 1)
        self.assertEqual(roads[0]["driving_side"], "left")
        self.assertEqual([s["a"] for s in segs[1:]], [s["b"] for s in segs[:-1]])
        self.assertAlmostEqual(sum(s["length_m"] for s in segs), 500, places=1)

    def test_obb(self):
        cx, cy, l, w, yaw = geom.min_area_rect([(0, 0), (10, 0), (10, 4), (0, 4)])
        self.assertAlmostEqual(l, 10)
        self.assertAlmostEqual(w, 4)
        self.assertAlmostEqual(cx, 5)
        self.assertAlmostEqual(cy, 2)


def square(cx, cy, half):
    pts = [(cx - half, cy - half), (cx + half, cy - half), (cx + half, cy + half), (cx - half, cy + half)]
    ring = [[lonlat(*p)["lon"], lonlat(*p)["lat"]] for p in pts]
    return {"type": "Polygon", "coordinates": [ring + [ring[0]]]}


def ovt(fid, geom_, dataset, record_id=None, **props):
    return {"type": "Feature", "id": fid, "geometry": geom_,
            "properties": {"sources": [{"dataset": dataset, "record_id": record_id, "license": "ODbL-1.0"}],
                           "is_underground": False, **props}}


class TestOvertureMerge(unittest.TestCase):
    def setUp(self):
        from tricity import overture
        self.overture = overture
        self.tmp = tempfile.mkdtemp()
        self.data = GeoData(fixture(self.tmp), FRAME)
        self.keep = lambda p: abs(p[0]) <= 1000 and abs(p[1]) <= 1000
        self.osm = generate_buildings.generate(self.data, self.keep, [])

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def merge(self, feats, overrides=()):
        return self.overture.merge(feats, FRAME, self.keep, list(overrides), self.osm)

    def test_same_osm_way_is_not_duplicated(self):
        added, rep = self.merge([ovt("a", square(25, 25, 5), "OpenStreetMap", "w200@3")])
        self.assertEqual(added, [])
        self.assertEqual(rep["skipped_same_osm_way"], 1)

    def test_ml_footprint_overlapping_osm_is_dropped(self):
        added, rep = self.merge([ovt("b", square(60, 65, 8), "Google Open Buildings")])
        self.assertEqual(added, [])
        self.assertEqual(rep["skipped_overlaps_osm"], 1)

    def test_new_ml_footprint_added_with_estimates(self):
        added, rep = self.merge([ovt("c", square(400, 400, 6), "Microsoft ML Buildings"),
                                 ovt("d", square(500, 400, 2), "Google Open Buildings"),
                                 ovt("e", square(600, 400, 15), "Google Open Buildings")])
        by = {b["id"]: b for b in added}
        self.assertEqual(by["ovt_c"]["class"], "residential")      # 144 m2
        self.assertEqual(by["ovt_d"]["class"], "minor")            # 16 m2
        self.assertEqual(by["ovt_e"]["class"], "unknown")          # 900 m2
        for b in added:
            self.assertIn("class", b["estimated"])
            self.assertIn("height", b["estimated"])
        self.assertEqual(rep["by_source"], {"Google Open Buildings": 2, "Microsoft ML Buildings": 1})

    def test_outside_region_and_override(self):
        ov = [(lambda fid, c: fid == "ovt_g", {"zone": "amity_campus"})]
        added, rep = self.merge([ovt("f", square(5000, 0, 5), "Google Open Buildings"),
                                 ovt("g", square(300, -300, 5), "Google Open Buildings")], ov)
        self.assertEqual(rep["skipped_outside_region"], 1)
        self.assertEqual(added[0]["override"], {"zone": "amity_campus"})

    def test_merge_is_deterministic(self):
        feats = [ovt(str(i), square(300 + 20 * i, 300, 4), "Google Open Buildings") for i in range(5)]
        a, _ = self.merge(feats)
        b, _ = self.merge(list(reversed(feats)))
        self.assertEqual(json.dumps(a, sort_keys=True), json.dumps(b, sort_keys=True))


class TestRealRegion(unittest.TestCase):
    REGION = "mohali_82a_amity"

    @unittest.skipUnless((ROOT / "WorldData" / "Raw" / "mohali_82a_amity" / "osm_merged.json").exists(),
                         "region not downloaded")
    def test_offline_regeneration_is_bit_identical(self):
        import compile_region
        import validate_world
        out = tempfile.mkdtemp()
        try:
            m1, *_ = compile_region.compile_region(self.REGION, out_root=out)
            m2, changed, _, _ = compile_region.compile_region(self.REGION, out_root=out)
            self.assertEqual(m1["content_sha256"], m2["content_sha256"])
            self.assertEqual(changed, [])
            failed = [r for r in validate_world.run_checks(Path(out) / self.REGION) if not r[1]]
            self.assertEqual(failed, [])
        finally:
            shutil.rmtree(out)


if __name__ == "__main__":
    unittest.main()

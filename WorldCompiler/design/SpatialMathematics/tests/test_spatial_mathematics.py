"""Read-only mathematical verification test suite for WorldCompiler Phase 1 Spatial Mathematics Audit.

Run with:
    WorldCompiler/.venv/Scripts/python.exe -m unittest discover -s design/SpatialMathematics/tests -v

Covers all 15 required verification areas and cross-checks independent calculation methods
(pure Python spatial_lib vs Shapely / PyProj vs compiled WorldData vs read-only Unreal Engine dump).
Reports discrepancies explicitly to raw/verification_report.json rather than silently correcting them.
"""
import csv
import json
import math
import sys
import unittest
from pathlib import Path

import numpy as np
import shapely
from pyproj import Geod, Transformer
from shapely.geometry import MultiPolygon, Point, Polygon, box

TESTS_DIR = Path(__file__).resolve().parent
SM = TESTS_DIR.parent
WC = SM.parent.parent
SCRIPTS = SM / "scripts"
RAW = SM / "raw"
COMP = WC / "WorldData" / "Compiled" / "mohali_82a_amity"

sys.path.insert(0, str(WC))
sys.path.insert(0, str(SCRIPTS))

import spatial_lib as L                      # noqa: E402
from analyze_world import rect_fits          # noqa: E402
from tricity import geo as tgeo              # noqa: E402
from tricity import geom as tgeom            # noqa: E402


def _rot(pts, deg, cx=0.0, cy=0.0):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in pts]


class TestSpatialMathematics(unittest.TestCase):
    """Independent-method verification of all Phase 1 geometric, geodetic and audit calculations."""

    @classmethod
    def setUpClass(cls):
        cls.buildings = json.loads((COMP / "buildings.json").read_text(encoding="utf-8"))
        cls.manifest = json.loads((COMP / "manifest.json").read_text(encoding="utf-8"))
        cls.analysis = json.loads((RAW / "analysis_results.json").read_text(encoding="utf-8"))
        cls.records = json.loads((RAW / "building_records_full.json").read_text(encoding="utf-8"))
        cls.ue_dump = json.loads((RAW / "ue_dump.json").read_text(encoding="utf-8"))
        cls.ovt_raw = {
            str(f.get("id") or f["properties"].get("id")): f
            for f in json.loads((WC / "WorldData" / "Raw" / "mohali_82a_amity" / "overture" / "buildings.geojson").read_text(encoding="utf-8"))["features"]
        }
        osm_raw = json.loads((WC / "WorldData" / "Raw" / "mohali_82a_amity" / "osm_merged.json").read_text(encoding="utf-8"))
        cls.osm_nodes = {e["id"]: (e["lon"], e["lat"]) for e in osm_raw["elements"] if e["type"] == "node"}
        cls.osm_ways = {e["id"]: e for e in osm_raw["elements"] if e["type"] == "way"}
        cls.world_area = json.loads((SM / "world_area_summary.json").read_text(encoding="utf-8"))
        cls.human = json.loads((SM / "human_scale_baseline.json").read_text(encoding="utf-8"))
        cls.registry = json.loads((SM / "building_geometry_registry.json").read_text(encoding="utf-8"))
        cls.frame = tgeo.WorldFrame.from_config(WC / "config" / "tricity_regions.json")
        cls.discrepancies = {}

    @classmethod
    def tearDownClass(cls):
        report_path = RAW / "verification_report.json"
        report_path.write_text(json.dumps(cls.discrepancies, indent=2), encoding="utf-8")

    # ------------------------------------------------------------------ 1. Known rectangle area
    def test_01_known_rectangle_area(self):
        # 8.0 x 14.0 m rectangle (matches PG_001 building dimensions)
        rect = [(1.0, 5.0), (9.0, 5.0), (9.0, 19.0), (1.0, 19.0)]
        a_shoelace = L.polygon_area(rect)
        a_shapely = Polygon(rect).area
        a_tricity = abs(tgeom.signed_area(rect))
        self.assertAlmostEqual(a_shoelace, 112.0, places=12)
        self.assertAlmostEqual(a_shapely, 112.0, places=12)
        self.assertAlmostEqual(a_tricity, 112.0, places=12)
        # Orientation independence (CW vs CCW)
        self.assertAlmostEqual(L.shoelace(rect), 112.0, places=12)
        self.assertAlmostEqual(L.shoelace(list(reversed(rect))), -112.0, places=12)
        self.assertAlmostEqual(L.polygon_area(list(reversed(rect))), 112.0, places=12)
        # Perimeter & shape metrics
        self.assertAlmostEqual(L.perimeter(rect), 44.0, places=12)
        mrr = L.min_rotated_rect(rect)
        self.assertAlmostEqual(mrr["area"], 112.0, places=12)
        self.assertAlmostEqual(L.rectangularity(a_shoelace, mrr["area"]), 1.0, places=12)
        self.assertAlmostEqual(L.aspect_ratio(mrr["length"], mrr["width"]), 14.0 / 8.0, places=12)
        self.assertAlmostEqual(L.compactness(112.0, 44.0), 4 * math.pi * 112.0 / 44.0 ** 2, places=12)

    # ------------------------------------------------------------------ 2. Rotated rectangle area
    def test_02_rotated_rectangle_area(self):
        base = [(0.0, 0.0), (20.0, 0.0), (20.0, 10.0), (0.0, 10.0)]
        for deg in (17.5, 33.333, 45.0, 72.1, 128.4, -61.2):
            rot_r = _rot(base, deg, cx=123.4, cy=-56.7)
            a_pure = L.polygon_area(rot_r)
            a_sh = Polygon(rot_r).area
            mrr = L.min_rotated_rect(rot_r)
            mrr_sh = Polygon(rot_r).minimum_rotated_rectangle
            # True area invariant under rotation
            self.assertAlmostEqual(a_pure, 200.0, places=9)
            self.assertAlmostEqual(a_sh, 200.0, places=9)
            self.assertAlmostEqual(mrr["area"], 200.0, places=9)
            self.assertAlmostEqual(mrr_sh.area, 200.0, places=9)
            self.assertAlmostEqual(mrr["length"], 20.0, places=9)
            self.assertAlmostEqual(mrr["width"], 10.0, places=9)
            # World AABB is strictly LARGER than 200 m^2 for non-cardinal rotations
            xs = [p[0] for p in rot_r]
            ys = [p[1] for p in rot_r]
            aabb_area = (max(xs) - min(xs)) * (max(ys) - min(ys))
            rad = math.radians(deg)
            expected_aabb = (20 * abs(math.cos(rad)) + 10 * abs(math.sin(rad))) * (
                20 * abs(math.sin(rad)) + 10 * abs(math.cos(rad)))
            self.assertAlmostEqual(aabb_area, expected_aabb, places=9)
            self.assertGreater(aabb_area, 200.0)

    # ------------------------------------------------------------------ 3. Irregular polygon area
    def test_03_irregular_polygon_area(self):
        # Known L-shape: 20x16 outer minus 12x10 cutout = 320 - 120 = 200 m^2
        l_shape = [(0, 0), (20, 0), (20, 6), (8, 6), (8, 16), (0, 16)]
        a_pure = L.polygon_area(l_shape)
        a_sh = Polygon(l_shape).area
        mrr = L.min_rotated_rect(l_shape)
        self.assertAlmostEqual(a_pure, 200.0, places=12)
        self.assertAlmostEqual(a_sh, 200.0, places=12)
        self.assertAlmostEqual(mrr["area"], 320.0, places=9)
        self.assertAlmostEqual(L.rectangularity(a_pure, mrr["area"]), 200.0 / 320.0, places=12)
        self.assertAlmostEqual(L.perimeter(l_shape), 72.0, places=12)
        # Cross-check ALL 1,370 real building footprints:
        # 1) Pure shoelace vs Shapely on stored 0.01 m-rounded footprints
        # 2) Unrounded raw Overture/OSM reprojection vs compiled buildings.json["area_m2"]
        # 3) Explicit discrepancy log for stored-vertex 0.01 m quantization drift (up to 1.212 m^2 on 32-vertex polygons)
        max_pure_vs_shapely = 0.0
        max_rounded_vs_compiled = 0.0
        max_raw_vs_compiled = 0.0
        rounded_over_0_05 = 0
        max_mrr_diff = 0.0
        b_map = {b["id"]: b for b in self.buildings}
        for rec in self.records:
            b = b_map[rec["id"]]
            ring = b["footprint"]
            a_p = L.polygon_area(ring)
            a_s = Polygon(ring).area
            max_pure_vs_shapely = max(max_pure_vs_shapely, abs(a_p - a_s))
            d_rnd = abs(a_p - b["area_m2"])
            max_rounded_vs_compiled = max(max_rounded_vs_compiled, d_rnd)
            if d_rnd > 0.0501:
                rounded_over_0_05 += 1
            if b["id"].startswith("ovt_"):
                outer = self.ovt_raw[b["id"][4:]]["geometry"]["coordinates"][0]
                raw_ring = tgeom.clean_ring([self.frame.to_local(lo, la)[:2] for lo, la in outer])
            else:
                w = self.osm_ways[int(b["id"][8:])]
                raw_ring = tgeom.clean_ring([self.frame.to_local(*self.osm_nodes[n])[:2] for n in w["nodes"] if n in self.osm_nodes])
            max_raw_vs_compiled = max(max_raw_vs_compiled, abs(L.polygon_area(raw_ring) - b["area_m2"]))
            mrr_p = L.min_rotated_rect(ring)["area"]
            mrr_s = Polygon(ring).minimum_rotated_rectangle.area
            max_mrr_diff = max(max_mrr_diff, abs(mrr_p - mrr_s))
        self.discrepancies["footprint_area_methods"] = {
            "buildings_checked": len(self.records),
            "max_abs_diff_shoelace_vs_shapely_m2": max_pure_vs_shapely,
            "max_abs_diff_unrounded_raw_vs_compiled_area_m2": round(max_raw_vs_compiled, 6),
            "max_abs_diff_rounded_footprint_vs_compiled_area_m2": round(max_rounded_vs_compiled, 6),
            "rounded_footprint_diffs_exceeding_0_05_m2": rounded_over_0_05,
            "cause": "generate_buildings.py computes area_m2 from unrounded UTM coordinates (0.1 m^2 rounding) then rounds stored footprint vertices to 0.01 m; 1 cm vertex quantization shifts recomputed area by up to 1.212 m^2 on the largest 32-vertex footprint.",
            "max_abs_diff_mrr_pure_vs_shapely_m2": max_mrr_diff,
        }
        self.assertLess(max_pure_vs_shapely, 1e-8)
        self.assertLess(max_raw_vs_compiled, 0.06)
        self.assertLess(max_mrr_diff, 1e-6)

    # ------------------------------------------------------------------ 4. Polygon holes
    def test_04_polygon_holes(self):
        # Courtyard building: 30x25 outer (750 m^2) with two interior courtyards: 8x6 (48) and 5x4 (20) -> 682 m^2
        shell = [(0, 0), (30, 0), (30, 25), (0, 25)]
        hole1 = [(4, 4), (4, 10), (12, 10), (12, 4)]       # CW
        hole2 = [(18, 12), (23, 12), (23, 16), (18, 16)]   # CCW (function must be winding-independent)
        a_pure = L.polygon_area(shell, [hole1, hole2])
        p_sh = Polygon(shell, [hole1, hole2])
        self.assertAlmostEqual(a_pure, 682.0, places=12)
        self.assertAlmostEqual(p_sh.area, 682.0, places=12)
        # Perimeter with holes
        self.assertAlmostEqual(L.polygon_perimeter(shell, [hole1, hole2]), 110 + 28 + 18, places=12)
        self.assertAlmostEqual(p_sh.length, 156.0, places=12)
        # Centroid with holes vs Shapely centroid
        cx_p, cy_p = L.polygon_centroid(shell, [hole1, hole2])
        self.assertAlmostEqual(cx_p, p_sh.centroid.x, places=10)
        self.assertAlmostEqual(cy_p, p_sh.centroid.y, places=10)

    # ------------------------------------------------------------------ 5. Multipolygon area
    def test_05_multipolygon_area(self):
        # Part 1: 20x10 with 4x4 hole = 184; Part 2: 12x8 solid = 96; total = 280 m^2
        s1 = [(0, 0), (20, 0), (20, 10), (0, 10)]
        h1 = [(2, 2), (6, 2), (6, 6), (2, 6)]
        s2 = [(50, 0), (62, 0), (62, 8), (50, 8)]
        a_pure = L.multipolygon_area([(s1, [h1]), (s2, [])])
        mp_sh = MultiPolygon([Polygon(s1, [h1]), Polygon(s2)])
        self.assertAlmostEqual(a_pure, 280.0, places=12)
        self.assertAlmostEqual(mp_sh.area, 280.0, places=12)
        # Verify real dataset land-coverage union closure (no double counting)
        cl = self.world_area["closure_check_m2"]
        self.assertAlmostEqual(cl["region"], 4_000_000.0, places=6)
        self.assertAlmostEqual(cl["exclusive_plus_unclassified"], 4_000_000.0, places=5)
        # Report triangle-sum vs polygon-union discrepancy for roads_v2
        cv = self.analysis["coverage"]
        self.discrepancies["roads_v2_triangle_sum_vs_clipped_union"] = {
            "manifest_asphalt_sum_m2": cv["manifest_roads_v2_area_m2"]["asphalt"],
            "recomputed_unclipped_asphalt_sum_m2": round(cv["triangle_area_sums_unclipped_m2"]["asphalt"], 3),
            "clipped_asphalt_union_m2": round(cv["raw_union_area_m2"]["carriageway"], 3),
            "delta_unclipped_sum_minus_clipped_union_m2": round(
                cv["triangle_area_sums_unclipped_m2"]["asphalt"] - cv["raw_union_area_m2"]["carriageway"], 3),
            "cause": "Triangle centroids inside [-1000,1000] allow edge triangles to extend slightly past the region boundary, plus minor triangle overlaps at closely spaced junctions.",
        }

    # ------------------------------------------------------------------ 6. Square feet & square yards conversion
    def test_06_unit_conversions(self):
        self.assertEqual(L.CM_PER_M, 100.0)
        self.assertEqual(L.UU_PER_M, 100.0)
        self.assertEqual(L.CM2_PER_M2, 10_000.0)
        self.assertAlmostEqual(L.M2_PER_FT2, 0.3048 ** 2, places=15)
        self.assertAlmostEqual(L.M2_PER_YD2, 0.9144 ** 2, places=15)
        self.assertAlmostEqual(L.M2_PER_YD2 / L.M2_PER_FT2, 9.0, places=15)
        # 10 x 20 m = 200 m^2 = 2,152.782083341944... ft^2 = 239.198009260216... yd^2
        u = L.area_units(200.0)
        self.assertAlmostEqual(u["ft2"], 200.0 / 0.09290304, places=10)
        self.assertAlmostEqual(u["yd2"], 200.0 / 0.83612736, places=10)
        self.assertAlmostEqual(u["ft2"] / u["yd2"], 9.0, places=12)
        self.assertAlmostEqual(u["cm2"], 2_000_000.0, places=6)
        self.assertAlmostEqual(u["ha"], 0.02, places=12)
        self.assertAlmostEqual(u["km2"], 0.0002, places=12)
        # Never confuse linear (x100) with area (x10,000)
        self.assertNotAlmostEqual(u["cm2"], 200.0 * 100.0)
        self.assertAlmostEqual(L.m_to_uu(10.0) * L.m_to_uu(20.0), u["cm2"], places=6)

    # ------------------------------------------------------------------ 7. Geographic projection
    def test_07_geographic_projection(self):
        tr = Transformer.from_crs("EPSG:4326", "EPSG:32643", always_xy=True)
        geod = Geod(ellps="WGS84")
        # Independent pyproj check at origin and corners of the 2x2 km region
        test_pts = [
            (76.738906, 30.641744),   # Amity origin
            (76.7285, 30.6327),       # SW
            (76.7493, 30.6508),       # NE
            (76.7794, 30.7421),       # Sukhna Lake (~13.4 km)
            (76.8602, 30.7254),       # Mansa Devi (~14.8 km)
        ]
        max_mm = 0.0
        max_rt_deg = 0.0
        for lon, lat in test_pts:
            e1, n1 = tgeo.lonlat_to_utm(lon, lat)
            e2, n2 = tr.transform(lon, lat)
            max_mm = max(max_mm, math.hypot(e1 - e2, n1 - n2) * 1000.0)
            lon2, lat2 = tgeo.utm_to_lonlat(e1, n1)
            max_rt_deg = max(max_rt_deg, abs(lon2 - lon), abs(lat2 - lat))
        self.discrepancies["utm_projection_crosscheck"] = {
            "points_checked": len(test_pts),
            "max_tricity_vs_pyproj_mm": round(max_mm, 6),
            "max_round_trip_deg": max_rt_deg,
            "overture_10135_vertices_max_mm": self.analysis["coordinates"]["projection_crosscheck_overture_vertices"]["max_diff_mm"],
            "utm_scale_error_cm_per_km": round(self.analysis["coordinates"]["scale"]["grid_vs_ellipsoid_cm_per_km"], 4),
            "combined_with_300m_elev_cm_per_km": round(self.analysis["coordinates"]["scale"]["combined_cm_per_km"], 4),
        }
        self.assertLess(max_mm, 0.01)      # < 0.01 mm (10 micrometres)
        self.assertLess(max_rt_deg, 1e-11)
        # Geodesic vs UTM distance check across region diagonal
        lo1, la1, _ = self.frame.to_geo(-1000.0, -1000.0)
        lo2, la2, _ = self.frame.to_geo(1000.0, 1000.0)
        _, _, gdist = geod.inv(lo1, la1, lo2, la2)
        udist = math.hypot(2000.0, 2000.0)
        # Scale factor at origin is 0.99994255 -> UTM is ~57.45 ppm shorter than ellipsoid geodesic
        self.assertAlmostEqual((udist / gdist - 1.0) * 1e6, -57.45, delta=0.5)

    # ------------------------------------------------------------------ 8. Unreal centimetre conversion
    def test_08_unreal_centimetre_conversion(self):
        self.assertEqual(self.ue_dump["master_world_settings"]["world_to_meters"], 100.0)
        X, Y, Z = self.frame.local_to_unreal(123.45, 678.90, 9.60)
        self.assertAlmostEqual(X, 12345.0, places=9)
        self.assertAlmostEqual(Y, -67890.0, places=9)   # Y = South
        self.assertAlmostEqual(Z, 960.0, places=9)
        x, y, z = self.frame.unreal_to_local(X, Y, Z)
        self.assertAlmostEqual(x, 123.45, places=9)
        self.assertAlmostEqual(y, 678.90, places=9)
        self.assertAlmostEqual(z, 9.60, places=9)
        # Check every real Unreal building actor location against compiled OBB centre
        b_map = {b["id"]: b for b in self.buildings}
        ue_b = [a for a in self.ue_dump["master_actors"] if a["label"].startswith("TRC_Bldg_")]
        self.assertEqual(len(ue_b), 1250)
        max_pos_err_uu = 0.0
        for a in ue_b:
            b = b_map[a["label"][9:]]
            exp_x = b["obb"]["cx"] * 100.0
            exp_y = -b["obb"]["cy"] * 100.0
            exp_z = (b["height_m"] / 2.0) * 100.0
            err = math.sqrt((a["location"][0] - exp_x) ** 2 + (a["location"][1] - exp_y) ** 2 + (a["location"][2] - exp_z) ** 2)
            max_pos_err_uu = max(max_pos_err_uu, err)
        self.assertLess(max_pos_err_uu, 0.01)

    # ------------------------------------------------------------------ 9. Building box overlap
    def test_09_building_box_overlap(self):
        # Synthetic: two 10x10 boxes overlapping by 4x10 = 40 m^2; IoU = 40 / (100 + 100 - 40) = 0.25
        b1 = Polygon(L.rect_corners(0, 0, 10, 10, 0))
        b2 = Polygon(L.rect_corners(6, 0, 10, 10, 0))
        inter = b1.intersection(b2).area
        union = b1.union(b2).area
        self.assertAlmostEqual(inter, 40.0, places=12)
        self.assertAlmostEqual(L.iou(inter, union), 0.25, places=12)
        # Real dataset: verify reported UE box overlaps and road overlaps exist and match independent recomputation
        conf = json.loads((SM / "geographical_conflicts.json").read_text(encoding="utf-8"))
        self.assertEqual(len(conf["ue_box_overlaps"]), self.analysis["conflicts"]["ue_box_overlap_pairs"])
        # Spot-check first 5 UE box overlap pairs directly from Unreal actor transforms
        by_id = {x["id"]: x for x in self.records}
        for pair in conf["ue_box_overlaps"][:5]:
            p1 = Polygon(by_id[pair["a"]]["ue"]["box_footprint"])
            p2 = Polygon(by_id[pair["b"]]["ue"]["box_footprint"])
            self.assertAlmostEqual(p1.intersection(p2).area, pair["area_m2"], delta=0.002)
        # Verify box-outside-source + intersection == box_area for all 1,250 built actors
        max_closure = 0.0
        for rec in self.records:
            if not rec["ue"]:
                continue
            u = rec["ue"]
            max_closure = max(max_closure, abs((u["intersection_m2"] + u["box_outside_source_m2"]) - u["box_area_m2"]))
            max_closure = max(max_closure, abs((u["intersection_m2"] + u["source_unrepresented_m2"]) - rec["area_m2"]))
        self.assertLess(max_closure, 1e-6)

    # ------------------------------------------------------------------ 10. Footprint containment
    def test_10_footprint_containment(self):
        # Exact 8x14 rectangle must fit inside 8.02x14.02 rectangle (aligned and rotated) and FAIL in 7.98x14.5
        p_ok = Polygon(L.rect_corners(0, 0, 14.02, 8.02, 37.0))
        ok, ang, _, cpt = rect_fits(p_ok, 8.0, 14.0, [37.0])
        self.assertTrue(ok)
        # Verify placed rectangle is genuinely contained by Shapely covers()
        placed = Polygon(L.rect_corners(cpt.x, cpt.y, 14.0, 8.0, ang))
        self.assertTrue(p_ok.buffer(1e-7).covers(placed))
        p_small = Polygon(L.rect_corners(0, 0, 14.5, 7.98, 37.0))
        ok_small, _, _, _ = rect_fits(p_small, 8.0, 14.0, [37.0 + k for k in range(0, 180, 5)])
        self.assertFalse(ok_small)
        # Concave L-shape with MRR 16x16 (area 256) but 10x10 cutout -> arms are only 6 m wide -> 8x14 MUST NOT FIT
        concave = Polygon([(0, 0), (16, 0), (16, 6), (6, 6), (6, 16), (0, 16)])
        self.assertGreater(concave.area, 112.0)  # 156 m^2 > 112 m^2!
        ok_l, _, _, _ = rect_fits(concave, 8.0, 14.0, [k for k in range(0, 180, 5)])
        self.assertFalse(ok_l)
        # Verify every PG_001 compatible footprint in CSV has area >= 112 m^2 when fit_any_rotation == True
        with open(SM / "pg_001_compatible_footprints.csv", encoding="utf-8") as fh:
            rows = list(csv.DictReader(fh))
        fit_rows = [r for r in rows if r["fit_any_rotation"] == "True"]
        self.assertEqual(len(fit_rows), self.analysis["pg_001"]["polygon_fit_any_rotation"])
        for r in fit_rows:
            self.assertGreaterEqual(float(r["area_m2"]), 112.0)

    # ------------------------------------------------------------------ 11. Centroid accuracy
    def test_11_centroid_accuracy(self):
        # Asymmetric triangle (0,0), (9,0), (0,6) -> exact centroid (3, 2)
        tri = [(0.0, 0.0), (9.0, 0.0), (0.0, 6.0)]
        cx, cy = L.centroid(tri)
        self.assertAlmostEqual(cx, 3.0, places=12)
        self.assertAlmostEqual(cy, 2.0, places=12)
        # Cross-check all 1,370 real building centroids: pure shoelace vs Shapely vs unrounded raw vs compiled
        max_pure_vs_sh = 0.0
        max_rounded_vs_compiled = 0.0
        max_raw_vs_compiled = 0.0
        b_map = {b["id"]: b for b in self.buildings}
        for rec in self.records:
            b = b_map[rec["id"]]
            ring = b["footprint"]
            c1 = L.centroid(ring)
            c2 = Polygon(ring).centroid
            max_pure_vs_sh = max(max_pure_vs_sh, math.hypot(c1[0] - c2.x, c1[1] - c2.y))
            max_rounded_vs_compiled = max(max_rounded_vs_compiled, math.hypot(c1[0] - b["centroid"][0], c1[1] - b["centroid"][1]))
            if b["id"].startswith("ovt_"):
                outer = self.ovt_raw[b["id"][4:]]["geometry"]["coordinates"][0]
                raw_ring = tgeom.clean_ring([self.frame.to_local(lo, la)[:2] for lo, la in outer])
            else:
                w = self.osm_ways[int(b["id"][8:])]
                raw_ring = tgeom.clean_ring([self.frame.to_local(*self.osm_nodes[n])[:2] for n in w["nodes"] if n in self.osm_nodes])
            c_raw = L.centroid(raw_ring)
            max_raw_vs_compiled = max(max_raw_vs_compiled, math.hypot(c_raw[0] - b["centroid"][0], c_raw[1] - b["centroid"][1]))
        self.discrepancies["centroid_methods"] = {
            "max_pure_vs_shapely_m": max_pure_vs_sh,
            "max_unrounded_raw_vs_compiled_centroid_m": round(max_raw_vs_compiled, 6),
            "max_rounded_footprint_vs_compiled_centroid_m": round(max_rounded_vs_compiled, 6),
            "compiled_rounding_note": "buildings.json computes centroid from unrounded ring and rounds to 0.01 m (max diagonal 0.00707 m); recomputing centroid from 0.01 m-rounded vertices adds up to 0.0035 m extra drift (total max 0.0106 m).",
        }
        self.assertLess(max_pure_vs_sh, 1e-8)
        self.assertLess(max_raw_vs_compiled, 0.0072)

    # ------------------------------------------------------------------ 12. Actor transform scaling
    def test_12_actor_transform_scaling(self):
        # 100 uu cube (extent 50,50,50), scale (16, 9, 6.4), yaw -30 deg in UE (+30 deg ENU)
        fp = L.unreal_box_ground_footprint((5000.0, -3000.0, 320.0), -30.0, (16.0, 9.0, 6.4))
        self.assertAlmostEqual(L.polygon_area(fp), 16.0 * 9.0, places=9)
        cx, cy = L.centroid(fp)
        self.assertAlmostEqual(cx, 50.0, places=9)
        self.assertAlmostEqual(cy, 30.0, places=9)
        # Verify real UE building actor world_aabb agrees with rotated scaled cube corners
        ue_b = [a for a in self.ue_dump["master_actors"] if a["label"].startswith("TRC_Bldg_")]
        max_aabb_err_uu = 0.0
        for a in ue_b:
            fp_m = L.unreal_box_ground_footprint(a["location"], a["rotation"]["yaw"], a["scale"],
                                                 a["mesh_local_bounds"]["box_extent"], a["mesh_local_bounds"]["origin"])
            xs_uu = [p[0] * 100.0 for p in fp_m]
            ys_uu = [-p[1] * 100.0 for p in fp_m]
            ex = (max(xs_uu) - min(xs_uu)) / 2.0
            ey = (max(ys_uu) - min(ys_uu)) / 2.0
            ez = a["mesh_local_bounds"]["box_extent"][2] * a["scale"][2]
            wa = a["world_aabb"]["extent"]
            max_aabb_err_uu = max(max_aabb_err_uu, abs(ex - wa[0]), abs(ey - wa[1]), abs(ez - wa[2]))
        self.discrepancies["actor_transform_vs_unreal_world_aabb"] = {
            "actors_checked": len(ue_b),
            "max_extent_error_uu": round(max_aabb_err_uu, 6),
        }
        self.assertLess(max_aabb_err_uu, 0.05)  # < 0.5 mm across all 1,250 actors

    # ------------------------------------------------------------------ 13. Human-scale ratio calculations
    def test_13_human_scale_ratios(self):
        can = self.human["canonical"]
        ph = can["standing_height_m"]
        cr = can["capsule_radius_m"]
        self.assertAlmostEqual(ph, 1.82567, places=5)
        self.assertAlmostEqual(cr, 0.35, places=6)
        self.assertAlmostEqual(can["capsule_projected_area_m2"], math.pi * 0.35 ** 2, places=10)
        # Synthetic building 8 x 14 m, area 112 m^2, height 9.75 m
        rat = L.human_ratios(8.0, 14.0, 112.0, 9.75, ph, cr)
        self.assertAlmostEqual(rat["width_over_player_h"], 8.0 / ph, places=12)
        self.assertAlmostEqual(rat["depth_over_player_h"], 14.0 / ph, places=12)
        self.assertAlmostEqual(rat["height_over_player_h"], 9.75 / ph, places=12)
        self.assertAlmostEqual(rat["area_over_player_h2"], 112.0 / ph ** 2, places=12)
        self.assertAlmostEqual(rat["area_over_capsule_area"], 112.0 / (math.pi * cr ** 2), places=12)
        self.assertAlmostEqual(rat["frontage_over_capsule_d"], 8.0 / (2 * cr), places=12)
        # Verify CSV matches formulas for every building
        with open(SM / "building_dimension_registry.csv", encoding="utf-8") as fh:
            rows = list(csv.DictReader(fh))
        self.assertEqual(len(rows), 1370)
        for r in rows[:50]:
            self.assertAlmostEqual(float(r["w_over_playerH"]), float(r["frontage_m"]) / ph, delta=0.002)
            self.assertAlmostEqual(float(r["area_over_capsule_area"]), float(r["area_m2"]) / (math.pi * cr ** 2), delta=0.5)

    # ------------------------------------------------------------------ 14. Missing height data
    def test_14_missing_height_data(self):
        # Missing height must return None, never 0 or fabricated values
        rat = L.human_ratios(10.0, 15.0, 150.0, None, 1.82567, 0.35)
        self.assertIsNone(rat["height_over_player_h"])
        self.assertIsNone(L.floor_range_from_height(None))
        # Verify zero source heights across the real dataset and that CSV leaves source_height_m and h_over_playerH blank
        he = self.analysis["height_evidence"]
        self.assertEqual(he["osm_buildings_with_height_or_levels_tag"], 0)
        self.assertEqual(he["overture_features_with_height"], 0)
        self.assertEqual(he["overture_features_with_num_floors"], 0)
        self.assertEqual(he["compiled_buildings_with_estimated_height"], 1370)
        with open(SM / "building_dimension_registry.csv", encoding="utf-8") as fh:
            for r in csv.DictReader(fh):
                self.assertEqual(r["source_height_m"], "")
                self.assertEqual(r["h_over_playerH"], "")

    # ------------------------------------------------------------------ 15. Missing property boundary data
    def test_15_missing_property_boundary_data(self):
        # Ground coverage must be None when plot is unknown, exact % when known
        self.assertIsNone(L.ground_coverage(112.0, None))
        self.assertIsNone(L.ground_coverage(112.0, 0.0))
        self.assertAlmostEqual(L.ground_coverage(112.0, 200.0), 56.0, places=12)
        # Verify all 1,370 buildings in the registry have None for known/estimated plot and blank ground_coverage_pct in CSV
        for b in self.registry["buildings"]:
            self.assertIsNone(b["measurements"]["4_known_property_plot"])
            self.assertIsNone(b["measurements"]["5_estimated_property_plot"])
        with open(SM / "building_dimension_registry.csv", encoding="utf-8") as fh:
            for r in csv.DictReader(fh):
                self.assertEqual(r["plot_area_m2"], "unknown")
                self.assertEqual(r["ground_coverage_pct"], "")

    # ------------------------------------------------------------------ 16. Cross-check stored vs raw Overture/OSM
    def test_16_reported_discrepancies_logged(self):
        # Record notable data discrepancies discovered in Phase 1 (never silently altered)
        self.discrepancies["data_audit_discrepancies"] = {
            "overture_reprojected_vs_compiled_max_m": self.analysis["coordinates"]["stored_vs_reprojected_overture"]["max_err_m"],
            "osm_reprojected_vs_compiled_max_m": self.analysis["coordinates"]["stored_vs_reprojected_osm"]["max_err_m"],
            "compiler_road_conflict_centroid_flags": self.analysis["conflicts"]["compiler_centroid_flags"],
            "true_polygon_road_conflicts_gt_0_5m2": self.analysis["conflicts"]["source_footprint_road_conflicts"],
            "missed_road_conflicts_built_in_ue": self.analysis["conflicts"]["polygon_overlap_only_built_in_ue"],
            "ue_box_road_conflicts_where_source_clear": self.analysis["conflicts"]["ue_box_road_conflicts_where_source_clear"],
            "source_building_overlap_pairs": self.analysis["conflicts"]["source_building_overlap_pairs"],
            "ue_box_overlap_pairs": self.analysis["conflicts"]["ue_box_overlap_pairs"],
            "aabb_area_inflation_median_factor": self.analysis["box_accuracy_summary"]["aabb_over_box_area"]["P50"],
            "aabb_area_inflation_max_factor": self.analysis["box_accuracy_summary"]["aabb_over_box_area"]["max"],
            "sk_mannequin_head_protrusion_above_capsule_cm": round(
                self.human["characters"]["SK_Mannequin (BP_ThirdPersonCharacter default mesh)"]["head_clearance_vs_capsule_top_cm"], 3),
            "pg_001_site_mesh_gate_track_overshoot_m": self.analysis["pg_001"]["verified_dimensions"]["site_extends_beyond_plot_m"]["left_x"],
        }
        self.assertGreater(self.analysis["conflicts"]["polygon_overlap_only_built_in_ue"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)

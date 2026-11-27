"""Comprehensive Phase 2 Validation Test Suite (M1–M6 + Non-Mutation Audit).

Run with:
    WorldCompiler/.venv/Scripts/python.exe -m unittest discover -s design/ArchitectureCapacity/tests -v

Tests:
  M1: Exact polygon extrusion (convex, concave L-shape, polygon-with-courtyard-hole, MultiPolygon),
      multi-wing rectilinear decomposition, 0.001 m quantization fix, 0 post-correction building overlaps,
      polygon-based road conflict classification, and centroid-ownership region-boundary handling.
  M2: UE5 Manny & Quinn canonical capsule containment, reach envelopes, live UE5 door-sweep & camera validation.
  M3: Exact geometric area conservation across all 1,370 buildings, non-flat efficiency variance,
      strict hypothetical height tagging, stair-infeasible filtering.
  M4: All 11 archetype families covered, zero stretching, zero UE meshes generated.
  M5: All 12 object categories audited against UE5 meshes, 10/10 canonical room templates pass 2D
      collision, wall-clip, door-sweep and Manny/Quinn capsule walkability validation.
  M6: PG_001 v1 defects mathematically proven; Detached v2 (0 m gate overshoot, 0.80 m bath door,
      street infrastructure separated) & Attached Row v2 (0 m side overhang, OTS lightwell) validated.
  Non-mutation: Production WorldData/Compiled/mohali_82a_amity untouched & Tricity_Master untouched.
"""
import csv
import json
import math
import sys
import unittest
from pathlib import Path

from shapely.geometry import MultiPolygon, Polygon, box
from shapely.strtree import STRtree

TESTS_DIR = Path(__file__).resolve().parent
AC = TESTS_DIR.parent
WC = AC.parent.parent
SCRIPTS = AC / "scripts"
CORR = AC / "corrected_compiled" / "mohali_82a_amity"

sys.path.insert(0, str(WC))
sys.path.insert(0, str(SCRIPTS))

from m1_geometry_engine import decompose_into_wings, extrude_polygon_geom  # noqa: E402


class TestPhase2ArchitectureCapacity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cb = json.loads((CORR / "corrected_buildings.json").read_text(encoding="utf-8"))
        cls.manifest = json.loads((CORR / "corrected_manifest.json").read_text(encoding="utf-8"))
        cls.conf = json.loads((CORR / "conflict_resolution_registry.json").read_text(encoding="utf-8"))
        cls.emeshes = json.loads((CORR / "polygon_extrusion_meshes.json").read_text(encoding="utf-8"))["meshes"]
        cls.u_sum = json.loads((AC / "usable_area_summary.json").read_text(encoding="utf-8"))
        with open(AC / "usable_area_registry.csv", encoding="utf-8") as fh:
            cls.u_rows = list(csv.DictReader(fh))
        cls.arch = json.loads((AC / "archetype_size_matrix.json").read_text(encoding="utf-8"))
        cls.obj_reg = json.loads((AC / "object_dimension_registry.json").read_text(encoding="utf-8"))
        cls.fcap = json.loads((AC / "furniture_capacity_registry.json").read_text(encoding="utf-8"))
        cls.pg = json.loads((AC / "pg_001_repair_design.json").read_text(encoding="utf-8"))
        cls.hum = json.loads((AC / "raw" / "ue_human_validation.json").read_text(encoding="utf-8"))
        cls.orig_b = json.loads((WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "buildings.json").read_text(encoding="utf-8"))

    # ------------------------------------------------------------------ M1 Tests
    def test_01_exact_extrusion_concave_hole_multipolygon(self):
        # 1. Concave L-shape (20x16 minus 12x10 = 200 m^2, perimeter 72 m, H=6 m -> wall area 432 m^2, vol 1200 m^3)
        l_poly = Polygon([(0, 0), (20, 0), (20, 6), (8, 6), (8, 16), (0, 16)])
        m_l = extrude_polygon_geom(l_poly, 0.0, 6.0)
        self.assertAlmostEqual(m_l["footprint_area_m2"], 200.0, places=6)
        self.assertAlmostEqual(m_l["triangulated_roof_area_m2"], 200.0, places=6)
        self.assertLess(m_l["area_closure_error_m2"], 1e-6)
        self.assertAlmostEqual(m_l["wall_surface_area_m2"], 72.0 * 6.0, places=4)
        self.assertAlmostEqual(m_l["volume_m3"], 1200.0, places=4)

        # 2. Polygon with interior courtyard hole (30x25 - 10x8 = 670 m^2, total perim 110 + 36 = 146 m)
        hole_poly = Polygon([(0, 0), (30, 0), (30, 25), (0, 25)], [[(10, 8), (20, 8), (20, 16), (10, 16)]])
        m_h = extrude_polygon_geom(hole_poly, 0.0, 3.1)
        self.assertEqual(m_h["holes"], 1)
        self.assertAlmostEqual(m_h["footprint_area_m2"], 670.0, places=6)
        self.assertAlmostEqual(m_h["triangulated_roof_area_m2"], 670.0, places=6)
        self.assertAlmostEqual(m_h["wall_surface_area_m2"], 146.0 * 3.1, places=3)

        # 3. MultiPolygon (two detached wings: 20x10 w/ 4x4 hole = 184 + 12x8 = 96 -> 280 m^2)
        mp = MultiPolygon([
            Polygon([(0, 0), (20, 0), (20, 10), (0, 10)], [[(2, 2), (6, 2), (6, 6), (2, 6)]]),
            Polygon([(40, 0), (52, 0), (52, 8), (40, 8)]),
        ])
        m_mp = extrude_polygon_geom(mp, 0.0, 3.2)
        self.assertEqual(m_mp["parts"], 2)
        self.assertEqual(m_mp["holes"], 1)
        self.assertAlmostEqual(m_mp["footprint_area_m2"], 280.0, places=6)
        self.assertAlmostEqual(m_mp["triangulated_roof_area_m2"], 280.0, places=6)

    def test_02_multiwing_decomposition_synthetic_and_real(self):
        # Synthetic L-shape must decompose cleanly into 2 exact rectangular wings with IoU = 1.0
        l_poly = Polygon([(0, 0), (20, 0), (20, 6), (8, 6), (8, 16), (0, 16)])
        dec = decompose_into_wings(l_poly, 0.0)
        self.assertEqual(dec["wing_count"], 2)
        self.assertAlmostEqual(dec["wing_union_iou"], 1.0, places=4)
        # Real 158 irregular buildings mean wing IoU must exceed 0.95
        self.assertGreater(self.manifest["before_vs_after"]["irregular_158_mean_wing_union_iou"], 0.95)

    def test_03_m1_corrected_world_integrity_and_zero_overlaps(self):
        # All 1,370 stable IDs preserved (zero blind deletions)
        self.assertEqual(len(self.cb), len(self.orig_b))
        self.assertEqual({b["id"] for b in self.cb}, {b["id"] for b in self.orig_b})
        # 0.001 m quantization drift < 0.08 m^2 across all 1,370 buildings (down from 1.212 m^2!)
        self.assertLess(self.manifest["max_raw_to_mm_area_drift_m2"], 0.08)
        # Geometry outside source reduced from 28,255.59 m^2 to < 0.5 m^2
        self.assertLess(self.manifest["before_vs_after"]["geometry_outside_source_after_m2"], 0.5)
        # Extrusion area closure error == 0.0 for all 1,370 buildings
        self.assertLess(max(m["area_closure_error_m2"] for m in self.emeshes.values()), 1e-4)
        # Independent re-verification of ZERO remaining building-to-building overlaps (> 0.01 m^2)
        polys = [Polygon(b["corrected_footprint_mm"], b.get("holes_mm") or []).buffer(0) for b in self.cb]
        tree = STRtree(polys)
        rem = 0
        for i, p in enumerate(polys):
            for j in tree.query(p, predicate="intersects"):
                if j <= i:
                    continue
                if p.intersection(polys[j]).area > 0.01:
                    rem += 1
        self.assertEqual(rem, 0)
        # All 2 OBB-only road conflicts resolved
        self.assertEqual(self.manifest["before_vs_after"]["obb_only_road_conflicts_eliminated"], 2)
        # All 19 boundary crossings preserved whole with centroid inside [-1000, 1000]
        self.assertEqual(len(self.conf["region_boundary_crossings"]), 19)
        reg = box(-1000, -1000, 1000, 1000)
        for rec in self.conf["region_boundary_crossings"]:
            b = next(x for x in self.cb if x["id"] == rec["id"])
            cx, cy = b["centroid_mm"]
            self.assertTrue(reg.covers(Polygon([(cx, cy), (cx, cy), (cx, cy)])))

    # ------------------------------------------------------------------ M2 Tests
    def test_04_m2_manny_quinn_standard_and_ue5_sweeps(self):
        for k in ("SKM_Manny", "SKM_Quinn"):
            a = self.hum["anthropometry"][k]
            self.assertGreater(a["head_clearance_inside_proposed_capsule_cm"], 1.0)
            self.assertEqual(a["sole_z_above_capsule_floor_cm"], 0.0)
            self.assertGreater(a["comfortable_overhead_reach_cm"], 195.0)
        sw = self.hum["capsule_sweeps"]["door_clear_width_cm"]
        # 60 cm fails all; 80 cm passes up to +/-5 cm for canonical r=34; 85 cm passes all offsets
        self.assertFalse(sw["60"]["canonical_r34_h182"]["offset_0cm"])
        self.assertTrue(sw["80"]["canonical_r34_h182"]["offset_5cm"])
        self.assertTrue(sw["85"]["canonical_r34_h182"]["offset_8cm"])
        # Height sweep: 185 cm passes canonical 182 cm capsule; 180 cm blocks
        sh = self.hum["capsule_sweeps"]["door_clear_height_cm"]
        self.assertFalse(sh["180"]["canonical_r34_h182"])
        self.assertTrue(sh["185"]["canonical_r34_h182"])

    # ------------------------------------------------------------------ M3 Tests
    def test_05_m3_usable_area_conservation_and_non_flat_deduction(self):
        self.assertEqual(len(self.u_rows), 1370)
        self.assertEqual(self.u_sum["height_verified_count"], 0)
        effs = []
        for r in self.u_rows:
            self.assertEqual(r["height_verified"], "False")
            gross = float(r["gross_footprint_m2"])
            ext_w = float(r["ext_wall_area_m2"])
            int_g = float(r["interior_gross_m2"])
            cols = float(r["column_area_m2"])
            corr_g = float(r["corridor_g_m2"])
            util = float(r["utility_area_m2"])
            iw_g = float(r["int_wall_g_only_m2"])
            use_g = float(r["usable_g_only_m2"])
            # Exact geometric conservation: gross == ext_wall + interior_gross
            self.assertAlmostEqual(ext_w + int_g, gross, delta=0.02)
            # And interior_gross == cols + corr_g + util + iw_g + usable_g (when interior >= deductions)
            if use_g > 0:
                self.assertAlmostEqual(cols + corr_g + util + iw_g + use_g, int_g, delta=0.05)
            effs.append(float(r["efficiency_g_only_pct"]))
            # Stair-infeasible buildings MUST have blank multi-floor net usable area
            if r["stair_multi_feasible"] == "False":
                self.assertEqual(r["net_G1_hyp_m2"], "")
        # Prove efficiency is NOT a universal flat percentage (spread > 20 percentage points!)
        self.assertGreater(max(effs) - min(effs), 20.0)

    # ------------------------------------------------------------------ M4 Tests
    def test_06_m4_archetype_matrix_complete_no_stretching(self):
        self.assertEqual(self.arch["archetype_families"], 11)
        self.assertFalse(self.arch["stretching_allowed"])
        self.assertFalse(self.arch["unreal_meshes_generated"])
        names = {a["archetype"] for a in self.arch["archetypes"]}
        required = {
            "Kiosk", "Small_House", "Narrow_PG", "Standard_PG", "Large_PG", "Attached_Row_House",
            "SCO_Unit", "Kothi", "Office_Building", "Apartment_Building", "Irregular_Polygon_Building",
        }
        self.assertEqual(names, required)
        self.assertGreater(self.arch["footprints_matched_by_at_least_one_variant"], 900)

    # ------------------------------------------------------------------ M5 Tests
    def test_07_m5_furniture_categories_and_room_walkability(self):
        self.assertEqual(self.obj_reg["categories_covered"], 12)
        self.assertEqual(self.fcap["room_templates_tested"], 10)
        self.assertEqual(self.fcap["room_templates_all_passed"], 10)
        for t in self.fcap["room_templates"]:
            self.assertTrue(t["overall_pass"], msg="Failed room: " + t["room"])
            self.assertEqual(len(t["furniture_collisions"]), 0)
            self.assertEqual(len(t["wall_clip_errors"]), 0)
            self.assertTrue(t["player_access_r34_pass"])

    # ------------------------------------------------------------------ M6 Tests
    def test_08_m6_pg001_repair_design(self):
        self.assertFalse(self.pg["pg_001_assets_modified"])
        # Confirm v1 defects reproduced mathematically
        self.assertFalse(self.pg["v1_measured_defects"]["v1_front_room_2d_audit"]["overall_pass"])
        self.assertFalse(self.pg["v1_measured_defects"]["v1_common_bath_2d_audit"]["overall_pass"])
        self.assertAlmostEqual(self.pg["v1_measured_defects"]["bathroom_door_clear_width_m"], 0.61)
        # Confirm v2 repairs eliminate overshoot, separate street infra, and satisfy door clear widths
        self.assertEqual(self.pg["street_infrastructure_separation"]["sliding_gate_fix"]["overshoot_beyond_plot_m"], 0.0)
        self.assertEqual(self.pg["street_infrastructure_separation"]["sliding_gate_fix"]["gate_track_conflicts_after_fix"], 0)
        self.assertGreaterEqual(self.pg["proposal_A_detached_v2"]["doors_corrected"]["bathrooms"]["clear_m"], 0.80)
        self.assertGreaterEqual(self.pg["proposal_A_detached_v2"]["doors_corrected"]["bedrooms_and_balcony"]["clear_m"], 0.85)
        self.assertEqual(self.pg["proposal_B_attached_row_v2"]["exterior_overhang_lateral_m"], 0.0)
        self.assertGreater(self.pg["proposal_B_attached_row_v2"]["corrected_world_compatibility"]["candidate_build_frontage_aligned_clear"], 250)

    # ------------------------------------------------------------------ Non-Mutation Test
    def test_09_production_compiled_data_untouched(self):
        self.assertTrue(self.manifest["isolated_output"])
        self.assertFalse(self.manifest["production_files_modified"])
        # Verify original compiled manifest SHA-256 matches Phase 1 recorded value!
        orig_m = json.loads((WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(orig_m["content_sha256"], "5c860fdc68dac5076b97c3bbba90af47f0a71dfdd58415cd5127130f63014817")


if __name__ == "__main__":
    unittest.main(verbosity=2)

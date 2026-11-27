"""Automated Verification Suite for Tricity Master World Geographical Architecture.

Run with:
    WorldCompiler/.venv/Scripts/python.exe -m unittest discover -s design/TricityMasterArchitecture/tests -v
"""
import json
import math
import unittest
from pathlib import Path

TESTS_DIR = Path(__file__).resolve().parent
TMA = TESTS_DIR.parent
WC = TMA.parent.parent


class TestTricityMasterArchitecture(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gt = json.loads((TMA / "global_tile_registry.json").read_text(encoding="utf-8"))
        cls.reg = json.loads((TMA / "region_registry.json").read_text(encoding="utf-8"))
        cls.tbc = json.loads((TMA / "terrain_boundary_contract.json").read_text(encoding="utf-8"))
        cls.rbc = json.loads((TMA / "road_boundary_connections.json").read_text(encoding="utf-8"))
        cls.gcm = json.loads((TMA / "geographical_coverage_map.json").read_text(encoding="utf-8"))
        cls.lm = json.loads((TMA / "landmark_coordinate_registry.json").read_text(encoding="utf-8"))
        cls.bse = json.loads((TMA / "building_spatial_eligibility.json").read_text(encoding="utf-8"))
        cls.own = json.loads((TMA / "compiler_ownership_schema.json").read_text(encoding="utf-8"))
        cls.ren = json.loads((TMA / "rendering_interface_schema.json").read_text(encoding="utf-8"))
        cls.dag = json.loads((TMA / "migration_dependency_graph.json").read_text(encoding="utf-8"))

    def test_01_all_16_docs_10_registries_5_maps_present(self):
        docs = [
            "00_MASTER_PLAN.md", "01_EXISTING_GEOGRAPHICAL_STATE.md", "02_GLOBAL_COORDINATE_CONTRACT.md",
            "03_MACRO_TILE_LATTICE.md", "04_TERRAIN_DATUM_AND_SEAMS.md", "05_REGION_SCOPED_COMPILER.md",
            "06_INCREMENTAL_SYNC_AND_ROLLBACK.md", "07_CROSS_TILE_ROAD_CONNECTIVITY.md",
            "08_SUKHNA_INTEGRATION_AUDIT.md", "09_AMITY_SUKHNA_CORRIDOR_PLAN.md",
            "10_LANDMARK_REGISTRY.md", "11_BUILDING_SPATIAL_ELIGIBILITY.md",
            "12_CLAUDE_INTERFACE_CONTRACT.md", "13_MASTER_WORLD_MIGRATION_PLAN.md",
            "14_VALIDATION_AND_ACCEPTANCE_TESTS.md", "15_APPROVAL_GATE.md",
        ]
        for d in docs:
            p = TMA / d
            self.assertTrue(p.exists() and p.stat().st_size > 800, msg=f"Missing/short doc: {d}")
        maps = [
            "01_tricity_macro_tile_lattice_and_coverage.png",
            "02_amity_sukhna_corridor_and_landmarks.png",
            "03_terrain_elevation_continuity_and_seams.png",
            "04_road_boundary_connections_graph.png",
            "05_sector82a_building_eligibility_and_context.png",
        ]
        for m in maps:
            p = TMA / "visualizations" / m
            self.assertTrue(p.exists() and p.stat().st_size > 20000, msg=f"Missing/small map: {m}")

    def test_02_negative_tile_index_bijection_and_lattice_math(self):
        lat = self.gt["lattice"]
        self.assertEqual(lat["component_quantum_m"], 252.0)
        self.assertEqual(lat["macro_tile_m"], 1008.0)
        self.assertEqual(lat["regional_tile_m"], 2016.0)
        self.assertEqual(lat["macro_tile_m"] % lat["component_quantum_m"], 0.0)
        self.assertEqual(lat["negative_index_examples"]["x=-0.001"]["ix"], -1)
        self.assertEqual(lat["negative_index_examples"]["x=-0.001"]["id"], "MT_m001_p000")
        self.assertEqual(lat["negative_index_examples"]["x=0.000"]["ix"], 0)
        self.assertEqual(lat["negative_index_examples"]["x=-1008.0"]["ix"], -1)
        self.assertEqual(lat["negative_index_examples"]["x=-1008.001"]["ix"], -2)
        tiles = self.gt["tiles"]
        self.assertEqual(len(tiles), 360)
        self.assertEqual(len({t["tile_id"] for t in tiles}), 360)
        # Verify Unreal Y-axis inversion on every tile
        for t in tiles:
            be = t["local_enu_bounds_m"]
            bu = t["unreal_world_bounds_cm"]
            self.assertAlmostEqual(bu["x_min_cm"], be["x_min"] * 100.0, places=1)
            self.assertAlmostEqual(bu["y_min_cm"], -be["y_max"] * 100.0, places=1)
            self.assertAlmostEqual(bu["y_max_cm"], -be["y_min"] * 100.0, places=1)

    def test_03_terrain_seam_proof_and_dsm_audit(self):
        dsm = self.tbc["dsm_vs_bare_earth_audit"]
        self.assertEqual(dsm["sha256"], "1f682577320595c6942e045dc4b46e697cbf49874236bc0c62da744f0b9b6142")
        self.assertGreater(dsm["dsm_minus_bare_on_buildings_m"]["max"], 0.1)
        tests = {p["pair"]: p for p in self.tbc["adjacent_tile_seam_tests"]}
        # Confirm legacy interior-only seam bug proven (> 20 cm cliff in 82A!)
        self.assertGreater(tests["sector_82a_urban_x0"]["legacy_interior_only_grading_max_seam_cm"], 20.0)
        # Confirm proposed shared-halo achieves < 0.5 mm f32 and 0 u16 steps on BOTH pairs
        for p in tests.values():
            self.assertLess(p["proposed_halo_grading_f32_max_diff_mm"], 0.5)
            self.assertEqual(p["proposed_u16_border_max_diff_steps"], 0)
            self.assertEqual(p["proposed_u16_border_max_diff_cm"], 0.0)
            self.assertLess(p["normal_diff_shared_halo_max_deg"], 0.05)

    def test_04_road_boundary_zero_duplicates_and_osrm_routes(self):
        c82 = self.rbc["compiled_region_analyses"]["mohali_82a_amity"]
        csk = self.rbc["compiled_region_analyses"]["chandigarh_sukhna"]
        self.assertEqual(c82["duplicate_segment_ids"], 0)
        self.assertEqual(csk["duplicate_segment_ids"], 0)
        self.assertEqual(c82["macro_1008m_tile_crossings_count"], 97)
        self.assertEqual(csk["macro_1008m_tile_crossings_count"], 205)
        cor = self.rbc["amity_to_sukhna_corridor_routes"]
        self.assertTrue(cor["available"])
        self.assertGreaterEqual(len(cor["routes"]), 2)
        self.assertGreater(cor["routes"][0]["road_network_distance_km"], 15.0)

    def test_05_building_eligibility_exact_containment_and_jlpl_fix(self):
        self.assertFalse(self.bse["stretching_allowed"])
        self.assertFalse(self.bse["pg_allocation_finalized"])
        self.assertEqual(self.bse["total_buildings"], 1370)
        self.assertEqual(self.bse["candidate_build_buildings"], 1197)
        # Verify 4 of 6 earlier approximate samples were formally rejected
        rej = [s for s in self.bse["previous_sample_reaudit"] if not s["exact_eligibility_pass"]]
        self.assertEqual(len(rej), 4)
        # Verify ZERO buildings inside JLPL Industrial NW (C03) are marked eligible for any PG template
        jlpl_b = [b for b in self.bse["buildings"] if b["urban_context_zone"] == "jlpl_sector82_industrial_nw"]
        self.assertGreater(len(jlpl_b), 150)
        for b in jlpl_b:
            pg_els = [t for t in b["eligible_templates_exact"] if "PG" in t]
            self.assertEqual(pg_els, [], msg=f"JLPL industrial bldg {b['building_id']} leaked PG eligibility!")

    def test_06_landmark_registry_honest_confidence_and_no_meshes(self):
        self.assertFalse(self.lm["meshes_generated"])
        by_id = {l["landmark_id"]: l for l in self.lm["landmarks"]}
        for req in ("LM_AMITY_PUNJAB", "LM_MARBELLA_GRAND", "LM_MCC_AEROCITY", "LM_FALCON_VIEW_JLPL", "LM_SUKHNA_LAKE", "LM_JLPL_IND_82"):
            self.assertIn(req, by_id)
        # Marbella, MCC, Falcon must carry explicit MEDIUM caveats (no false certainty!)
        for lid in ("LM_MARBELLA_GRAND", "LM_MCC_AEROCITY", "LM_FALCON_VIEW_JLPL"):
            self.assertTrue(by_id[lid]["confidence_level"].startswith("MEDIUM"))
            self.assertIsNotNone(by_id[lid]["ambiguity_or_caveat"])

    def test_07_ownership_and_claude_interface_contracts(self):
        self.assertTrue(self.own["manual_content_protection"]["prefix_only_deletion_forbidden"])
        self.assertEqual(len(self.own["operations"]), 9)
        self.assertEqual(self.ren["version"], "1.0.0")
        self.assertGreaterEqual(len(self.ren["published_geo_registries"]), 8)
        self.assertEqual(self.dag["current_stage"], "PLANNING_AND_READONLY_AUDIT_STOPPED_FOR_APPROVAL")

    def test_08_production_non_mutation(self):
        orig_m = json.loads((WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(orig_m["content_sha256"], "5c860fdc68dac5076b97c3bbba90af47f0a71dfdd58415cd5127130f63014817")


if __name__ == "__main__":
    unittest.main(verbosity=2)

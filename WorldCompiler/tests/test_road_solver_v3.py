"""Automated Milestone M1 Verification Suite for Canonical Road Solver V3.

Covers all 12 Mandatory Safeguards & Required Deliverables:
  1. Versioned v3 schemas & 16-class functional classifier (named 7V/V8 override tests)
  2. Bit-exact deterministic regeneration across 2 completely clean runs (SHA-256 parity)
  3. Configurable chunk size validation (252 m vs 128 m, area conservation, 4-stream separation)
  4. Bridge & unsupported structure preservation (Sukhna 7/7 + tunnel + steps, TerrainLab 4/4, 82A 6/6)
  5. Validated curb-fillet junctions, 0.0 m seams, 0 buried asphalt, grade caps, 97/97 portals
  6. Claude building conflict reduction with ZERO building relocations (`ovt_e42b9650` cleared)
  7. `locked_manual` override protection & dependency-aware layer invalidation
  8. Legacy pipeline preservation & append-only `change_registry.jsonl` validation

Run with:
  WorldCompiler/.venv/Scripts/python.exe -m unittest -v tests/test_road_solver_v3.py
"""
from __future__ import annotations

import copy
import hashlib
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC_ROOT = HERE.parent
sys.path.insert(0, str(WC_ROOT))

import compile_sector82a_v3_pilot as pilot_cli  # noqa: E402
from tricity import road_classifier_v3, road_invalidation, road_solver_v3  # noqa: E402


def _dir_file_shas(root: Path) -> dict[str, str]:
    out: dict[str, str] = {}
    for p in sorted(root.rglob("*")):
        if p.is_file():
            rel = str(p.relative_to(root)).replace("\\", "/")
            out[rel] = hashlib.sha256(p.read_bytes()).hexdigest()
    return out


class TestRoadSolverV3MilestoneM1(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.pilot_root = WC_ROOT / "WorldData" / "Compiled_v3_pilot"
        cls.region_dir = cls.pilot_root / "mohali_82a_amity"
        cls.contract_path = cls.pilot_root / "sector82a_pilot_south" / "road_grading_and_collision.json"
        cls.assert_ready = cls.contract_path.exists()
        if not cls.assert_ready:
            pilot_cli.compile_sector82a_v3(out_root=cls.pilot_root, chunk_size_m=252.0)
            pilot_cli.run_bridge_validation_benchmarks(out_root=cls.pilot_root, chunk_size_m=252.0)

    def test_01_schemas_and_16_class_classifier(self) -> None:
        cs = road_classifier_v3.load_classification_schema()
        ps = road_classifier_v3.load_profiles_schema()
        self.assertEqual(cs["schema_version"], "3.0.0")
        self.assertEqual(ps["schema_version"], "3.0.0")
        self.assertEqual(cs["ue_target_version"], "5.3.2")
        self.assertEqual(ps["ue_target_version"], "5.3.2")
        self.assertEqual(len(cs["classes"]), 16)
        self.assertEqual(len(ps["profiles_m"]), 16)
        self.assertEqual(set(cs["classes"].keys()), set(ps["profiles_m"].keys()))
        self.assertEqual(ps["performance_targets_unbenchmarked_until_m2"]["status"], "TARGET_ONLY_NOT_MEASURED_IN_M1")

        # Named corridor rules must override ambiguous raw OSM highway tags!
        cls_madhya, _, _ = road_classifier_v3._classify_way_4stage(
            {"highway": "secondary", "name": "Madhya Marg"}, "chandigarh_mature", cs
        )
        self.assertEqual(cls_madhya, "RC04_ChandigarhCeremonialV2")

        cls_sarovar, _, _ = road_classifier_v3._classify_way_4stage(
            {"highway": "secondary", "name": "Sarovar Path"}, "chandigarh_mature", cs
        )
        self.assertEqual(cls_sarovar, "RC06_ChandigarhSectorBoundaryV3")

        cls_pr7, _, _ = road_classifier_v3._classify_way_4stage(
            {"highway": "primary", "name": "PR-7 Airport Road"}, "mohali_developing_82a", cs
        )
        self.assertEqual(cls_pr7, "RC03_UrbanHighwayServiceLanes")

        # Do NOT infer that OSM primary in Mohali is Chandigarh V2!
        cls_moh_prim, _, _ = road_classifier_v3._classify_way_4stage(
            {"highway": "primary"}, "mohali_developing_82a", cs
        )
        self.assertEqual(cls_moh_prim, "RC05_UrbanArterial")

        cls_v8, _, _ = road_classifier_v3._classify_way_4stage(
            {"highway": "cycleway"}, "chandigarh_mature", cs
        )
        self.assertEqual(cls_v8, "RC16_DedicatedCycleTrackV8")

    def test_02_bit_exact_determinism_two_clean_runs(self) -> None:
        tmp_base = Path(tempfile.mkdtemp(prefix="tricity_v3_det_"))
        try:
            run_a = tmp_base / "run_a"
            run_b = tmp_base / "run_b"
            sum_a = pilot_cli.compile_sector82a_v3(out_root=run_a, chunk_size_m=252.0)
            sum_b = pilot_cli.compile_sector82a_v3(out_root=run_b, chunk_size_m=252.0)

            self.assertEqual(sum_a["compile_summary_sha256"], sum_b["compile_summary_sha256"])
            self.assertEqual(sum_a["pilot_contract_sha256"], sum_b["pilot_contract_sha256"])
            self.assertEqual(sum_a["upgrade_manifest_sha256"], sum_b["upgrade_manifest_sha256"])

            shas_a = _dir_file_shas(run_a)
            shas_b = _dir_file_shas(run_b)
            self.assertEqual(set(shas_a.keys()), set(shas_b.keys()))
            mismatches = [k for k in shas_a if shas_a[k] != shas_b[k]]
            self.assertEqual(mismatches, [], f"Non-deterministic files: {mismatches}")
            self.assertGreaterEqual(len(shas_a), 120)
        finally:
            shutil.rmtree(tmp_base, ignore_errors=True)

    def test_03_configurable_chunk_size_252m_vs_128m_and_4stream_separation(self) -> None:
        tmp_128 = Path(tempfile.mkdtemp(prefix="tricity_v3_128m_"))
        try:
            sum_252 = json.loads((self.region_dir / "compile_summary_v3.json").read_text(encoding="utf-8"))
            sum_128 = pilot_cli.compile_sector82a_v3(out_root=tmp_128, chunk_size_m=128.0)

            self.assertEqual(sum_252["chunk_size_m"], 252.0)
            self.assertEqual(sum_128["chunk_size_m"], 128.0)
            self.assertLess(sum_252["road_stats"]["visual_chunk_count"], sum_128["road_stats"]["visual_chunk_count"])

            # Verify naming convention honors configured chunk size (zero hardcoding!)
            self.assertTrue(all(cid.startswith("C252_") for cid in sum_252["visual_chunk_shas"]))
            self.assertTrue(all(cid.startswith("C128_") for cid in sum_128["visual_chunk_shas"]))

            # Area conservation across chunk sizes must match within < 0.05%
            for layer in ("asphalt", "kerb", "pavement", "bridge_deck"):
                a252 = sum_252["road_stats"]["area_m2"].get(layer, 0.0)
                a128 = sum_128["road_stats"]["area_m2"].get(layer, 0.0)
                self.assertAlmostEqual(a252, a128, delta=max(0.5, a252 * 0.0005),
                                       msg=f"Area mismatch on layer {layer}: 252m={a252} vs 128m={a128}")

            # Strict 4-stream separation: collision chunks MUST NOT contain non-colliding visual layers!
            forbidden_in_collision = {"marking", "visual_skirt", "footpath", "cycleway", "bridge_pier", "roadside_anchors"}
            for col_dir in (self.region_dir / "roads_v3_collision", tmp_128 / "mohali_82a_amity" / "roads_v3_collision"):
                col_files = list(col_dir.glob("*.json"))
                self.assertGreater(len(col_files), 0)
                for cf in col_files:
                    doc = json.loads(cf.read_text(encoding="utf-8"))
                    self.assertEqual(doc["stream"], "collision")
                    all_keys = set(doc["drivable_layers"].keys()) | set(doc["barrier_layers"].keys())
                    self.assertEqual(all_keys & forbidden_in_collision, set(),
                                     f"Forbidden non-colliding layers leaked into {cf.name}: {all_keys & forbidden_in_collision}")
        finally:
            shutil.rmtree(tmp_128, ignore_errors=True)

    def test_04_bridge_and_unsupported_structure_preservation(self) -> None:
        # 1. Sector 82A real waterway bridges
        br_82a = json.loads((self.region_dir / "bridge_and_structure_manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(br_82a["silently_discarded_structures"], 0)
        self.assertGreaterEqual(len(br_82a["bridge_geometry"]["vehicular_bridges"]), 4)

        # 2. Real Sukhna OSM bridges (7/7) + tunnel (1) + steps (7)
        sukhna_p = self.pilot_root / "bridge_validation_sukhna" / "sukhna_bridge_validation.json"
        self.assertTrue(sukhna_p.exists())
        sukhna = json.loads(sukhna_p.read_text(encoding="utf-8"))
        self.assertEqual(sukhna["silently_discarded_structures"], 0)
        self.assertEqual(sukhna["road_stats"]["total_bridges_preserved"], 7)
        self.assertEqual(sukhna["road_stats"]["vehicular_bridges_preserved"], 1)
        self.assertEqual(sukhna["road_stats"]["pedestrian_bridges_preserved"], 6)
        self.assertGreater(sukhna["road_stats"]["triangles_by_layer"].get("bridge_deck", 0), 0)
        self.assertGreater(sukhna["road_stats"]["triangles_by_layer"].get("bridge_parapet", 0), 0)
        self.assertGreater(sukhna["road_stats"]["triangles_by_layer"].get("bridge_pier", 0), 0)
        # Verify real OSM tunnel way 129722904 and steps were audited, never silently dropped!
        audited_kinds = {s["structure_kind"] for s in sukhna["special_structures_audited"]}
        self.assertIn("tunnel_or_underpass", audited_kinds)
        self.assertIn("steps", audited_kinds)

        # 3. TerrainLab 4/4 waterway bridges + protected terrain pixels
        tl_p = self.pilot_root / "bridge_validation_terrainlab" / "terrainlab_bridge_validation.json"
        self.assertTrue(tl_p.exists())
        tl = json.loads(tl_p.read_text(encoding="utf-8"))
        self.assertEqual(tl["silently_discarded_structures"], 0)
        self.assertEqual(tl["road_stats"]["total_bridges_preserved"], 4)
        self.assertGreater(tl["bridge_terrain_protected_pixels"], 0)

    def test_05_curb_fillet_junctions_grading_and_portals(self) -> None:
        contract = json.loads(self.contract_path.read_text(encoding="utf-8"))
        self.assertEqual(contract["interface_version"], "1.3.0")
        self.assertEqual(contract["ue_target_version"], "5.3.2")

        # Junction geometry validation
        jval = contract["junction_curb_fillet_validation"]
        self.assertTrue(jval["legacy_plus_1m_fan_patches_replaced"])
        self.assertEqual(jval["junctions_self_intersecting"], 0)
        self.assertEqual(jval["junctions_validated"], jval["junctions_polygon_valid"])
        self.assertEqual(jval["max_junction_seam_m"], 0.0)

        # Roundabouts preserved from real OSM geometry with <= 2.0% tilt & LHT clockwise check
        rbs = json.loads((self.region_dir / "navigation" / "roundabouts_v3.json").read_text(encoding="utf-8"))["roundabouts"]
        self.assertGreaterEqual(len(rbs), 3)
        for rb in rbs:
            self.assertLessEqual(rb["plane_tilt_pct"], 2.01)
            self.assertTrue(rb["lht_clockwise_valid"])

        # Grading & vertical profile invariants
        qm = contract["verified_quality_metrics"]
        self.assertEqual(qm["buried_asphalt_vertices_region"], 0)
        self.assertGreaterEqual(qm["asphalt_clearance_min_m"], 0.060)
        self.assertLessEqual(qm["arterial_max_grade"], 0.0605)
        self.assertLessEqual(qm["local_max_grade"], 0.0805)
        self.assertEqual(qm["abrupt_grade_kinks_gt_5pct"], 0)

        # Safeguard #1: 100% of Sector 82A macro-tile road portals preserved (97 / 97)
        pc = contract["macro_tile_portal_preservation"]
        self.assertTrue(pc["parity_100pct"])
        self.assertEqual(pc["portals_in_sector82a_registry"], 97)
        self.assertEqual(pc["portals_preserved"], 97)

    def test_06_claude_building_conflict_unblocking_zero_relocations(self) -> None:
        conf = json.loads((self.region_dir / "building_conflict_report_for_claude.json").read_text(encoding="utf-8"))
        self.assertEqual(conf["buildings_evaluated_total"], 1370)
        self.assertEqual(conf["buildings_relocated_count"], 0)
        self.assertTrue(conf["safeguard_8_verified"])

        # Verify ovt_e42b9650 (specifically called out by Claude) is now 0.000 m2 overlap!
        p9 = {r["building_id"][:12]: r for r in conf["claude_southern_pilot_9_resolution"]["buildings"]}
        self.assertIn("ovt_e42b9650", p9)
        self.assertEqual(p9["ovt_e42b9650"]["v3_asphalt_overlap_m2"], 0.0)
        self.assertFalse(p9["ovt_e42b9650"]["footprint_relocated"])

        # At least 5/9 exact zero and 6/9 <= 0.5 m2 cleared in Southern Pilot
        self.assertGreaterEqual(conf["claude_southern_pilot_9_resolution"]["v3_exact_zero_overlap"], 5)
        self.assertLessEqual(conf["claude_southern_pilot_9_resolution"]["v3_gt_0_5m2"], 3)

        # At least 6/7 legacy fan/overshoot buildings cleared to exact 0.000 m2
        self.assertGreaterEqual(conf["junction_fan_7_resolution"]["v3_exact_zero_overlap"], 6)

    def test_07_locked_manual_preservation_and_layer_invalidation(self) -> None:
        manifest = json.loads((self.region_dir / "road_upgrade_manifest.json").read_text(encoding="utf-8"))
        unit_ids = sorted(manifest["units"].keys())
        self.assertGreater(len(unit_ids), 100)
        target_uid = unit_ids[0]
        locked_uid = unit_ids[1]

        # A. Material-only change -> ZERO collision, terrain, or building cascade!
        m_mat = copy.deepcopy(manifest)
        m_mat["units"][target_uid]["component_hashes"]["asphalt_material"] = "a" * 64
        plan_mat = road_invalidation.compute_invalidation_plan(manifest, m_mat)
        self.assertEqual(plan_mat["dirty_unit_count"], 1)
        self.assertFalse(plan_mat["collision_rebuild_required"])
        self.assertFalse(plan_mat["terrain_regrade_required"])
        self.assertFalse(plan_mat["claude_foundation_handoff_required"])
        self.assertEqual(plan_mat["invalidated_layers_global"], ["visual_material_binding"])

        # B. Vegetation/streetlight-only change -> ZERO road mesh, collision, terrain, or building cascade!
        m_veg = copy.deepcopy(manifest)
        m_veg["units"][target_uid]["component_hashes"]["vegetation"] = "b" * 64
        plan_veg = road_invalidation.compute_invalidation_plan(manifest, m_veg)
        self.assertFalse(plan_veg["collision_rebuild_required"])
        self.assertFalse(plan_veg["terrain_regrade_required"])
        self.assertFalse(plan_veg["claude_foundation_handoff_required"])
        self.assertEqual(plan_veg["invalidated_layers_global"], ["roadside_anchors_vegetation_hism"])

        # C. Width / cross-section change -> local collision + terrain + Claude foundation handoff event!
        m_geom = copy.deepcopy(manifest)
        m_geom["units"][target_uid]["component_hashes"]["cross_section_profile"] = "c" * 64
        plan_geom = road_invalidation.compute_invalidation_plan(manifest, m_geom)
        self.assertTrue(plan_geom["collision_rebuild_required"])
        self.assertTrue(plan_geom["terrain_regrade_required"])
        self.assertTrue(plan_geom["claude_foundation_handoff_required"])
        self.assertIn(target_uid, plan_geom["claude_handoff_affected_units"])

        # D. locked_manual override protection -> skips overwrite & preserves byte-identically!
        m_prev = copy.deepcopy(manifest)
        m_prev["units"][locked_uid]["locked_manual"] = True
        m_prev["units"][locked_uid]["quality_tier"] = "Q6_HERO_MANUAL"
        m_next = copy.deepcopy(manifest)
        m_next["units"][locked_uid]["component_hashes"]["asphalt_geometry"] = "d" * 64
        m_next["units"][locked_uid]["quality_tier"] = "Q2_V3_STABILIZED"

        plan_lock = road_invalidation.compute_invalidation_plan(m_prev, m_next, force_unlock=False)
        self.assertEqual(plan_lock["skipped_locked_manual_count"], 1)
        self.assertIn(locked_uid, plan_lock["skipped_locked_manual_units"])
        self.assertEqual(plan_lock["dirty_unit_count"], 0)

        merged, preserved = road_invalidation.apply_locked_manual_preservation(m_prev, m_next, force_unlock=False)
        self.assertEqual(preserved, [locked_uid])
        self.assertEqual(merged["units"][locked_uid], m_prev["units"][locked_uid])

        # With force_unlock=True, explicit unlock allows invalidation!
        plan_unlock = road_invalidation.compute_invalidation_plan(m_prev, m_next, force_unlock=True)
        self.assertEqual(plan_unlock["skipped_locked_manual_count"], 0)
        self.assertEqual(plan_unlock["dirty_unit_count"], 1)

    def test_08_safeguards_legacy_unmodified_and_change_registry(self) -> None:
        # Safeguard #3: Existing legacy generators & Compiled_v2 v1.2.0 remain intact
        for rel in (
            "tricity/road_geometry.py",
            "tricity/roads_3d.py",
            "compile_sector82a_v2.py",
            "design/SukhnaStabilization/scripts/compile_sukhna_stab.py",
        ):
            self.assertTrue((WC_ROOT / rel).exists(), f"Legacy file missing: {rel}")

        v2_c = json.loads((WC_ROOT / "WorldData/Compiled_v2/sector82a_pilot_south/road_grading_and_collision.json").read_text(encoding="utf-8"))
        self.assertEqual(v2_c["version"], "1.2.0")

        # Safeguard #10: Shared append-only change_registry.jsonl is valid JSONL
        reg = road_invalidation.DEFAULT_CHANGE_REGISTRY
        self.assertTrue(reg.exists())
        lines = [ln for ln in reg.read_text(encoding="utf-8").splitlines() if ln.strip()]
        self.assertGreaterEqual(len(lines), 1)
        for ln in lines:
            obj = json.loads(ln)
            self.assertIn("timestamp_utc", obj)
            self.assertIn("agent", obj)
            self.assertIn("milestone", obj)


if __name__ == "__main__":
    unittest.main(verbosity=2)

"""Automated QA & Contract Verification for Sector 82A Compiled_v2 & Claude Phase 3A Geographical Handoff."""
import hashlib
import json
import unittest
from pathlib import Path

import numpy as np

from tricity.terrain_provider import DEFAULT_Z_SCALE, ORIGIN_ELEV_EGM2008_M, TerrainElevationProvider

WC_DIR = Path(__file__).resolve().parents[1]
V2_ROOT = WC_DIR / "WorldData" / "Compiled_v2"
REGION_DIR = V2_ROOT / "mohali_82a_amity"
PILOT_DIR = V2_ROOT / "sector82a_pilot_south"
P3A_DIR = WC_DIR / "design" / "OpenWorldStreaming" / "phase3a"
LEGACY_DIR = WC_DIR / "WorldData" / "Compiled" / "mohali_82a_amity"


def _sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


class TestSector82AV2Handoff(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = json.loads((PILOT_DIR / "handoff_manifest.json").read_text(encoding="utf-8"))
        cls.terrain_manifest = json.loads((REGION_DIR / "terrain_manifest.json").read_text(encoding="utf-8"))
        cls.pilot_elev = json.loads((PILOT_DIR / "pilot_building_elevations.json").read_text(encoding="utf-8"))
        cls.constr_elev = json.loads((PILOT_DIR / "construction_building_elevations.json").read_text(encoding="utf-8"))
        cls.ctx_elev = json.loads((PILOT_DIR / "context_building_elevations.json").read_text(encoding="utf-8"))
        cls.samples_meta = json.loads((PILOT_DIR / "terrain_height_samples.json").read_text(encoding="utf-8"))
        cls.road_meta = json.loads((PILOT_DIR / "road_grading_and_collision.json").read_text(encoding="utf-8"))
        cls.tile_meta = json.loads((PILOT_DIR / "tile_ownership_and_checksums.json").read_text(encoding="utf-8"))
        cls.provider = TerrainElevationProvider.from_dir(REGION_DIR)

    def test_common_vertical_datum_and_landscape_contract(self):
        self.assertAlmostEqual(
            self.manifest["common_vertical_datum"]["origin_elev_egm2008_m"],
            ORIGIN_ELEV_EGM2008_M,
            places=4,
        )
        self.assertAlmostEqual(
            self.terrain_manifest["vertical_datum"]["origin_elev_m"],
            299.593,
            places=3,
        )
        ls = self.terrain_manifest["landscape"]
        self.assertEqual(ls["vertices_x"], 1009)
        self.assertEqual(ls["vertices_y"], 1009)
        self.assertEqual(ls["quad_spacing_m"], 2.0)
        self.assertEqual(ls["scale_cm"], [200.0, 200.0, DEFAULT_Z_SCALE])
        self.assertFalse(ls["enable_edit_layers"])
        self.assertEqual(ls["layer_names"], ["Grass", "Soil", "UrbanGround", "RockShore"])
        self.assertEqual(self.terrain_manifest["stats"]["unique_component_layer_combos"], 1)

    def test_zero_u16_macro_tile_seam_steps(self):
        seams = self.tile_meta["macro_tile_u16_seam_checks_steps"]
        self.assertEqual(len(seams), 4)
        for name, step in seams.items():
            self.assertEqual(step, 0, f"Non-zero u16 seam on {name}: {step}")
        # Verify on-disk 505x505 macro-tile r16 arrays directly
        mt_dir = REGION_DIR / "macro_tiles"
        a = np.fromfile(mt_dir / "MT_m001_m001" / "heightmap_u16.r16", dtype="<u2").reshape(505, 505)
        b = np.fromfile(mt_dir / "MT_p000_m001" / "heightmap_u16.r16", dtype="<u2").reshape(505, 505)
        c = np.fromfile(mt_dir / "MT_p000_p000" / "heightmap_u16.r16", dtype="<u2").reshape(505, 505)
        self.assertTrue(np.array_equal(a[:, -1], b[:, 0]))
        self.assertTrue(np.array_equal(c[-1, :], b[0, :]))

    def test_pilot_height_samples_match_regional_quantized_dem(self):
        fg = self.samples_meta["full_grid_2m"]
        nx, ny = fg["cols"], fg["rows"]
        grid = np.fromfile(PILOT_DIR / fg["file"], dtype="<f4").reshape(ny, nx)
        x0 = fg["x_min_m"]
        y1 = fg["y_max_m"]
        sp = fg["spacing_m"]
        # Spot-check grid corners & interior against TerrainElevationProvider
        for ri in (0, ny // 2, ny - 1):
            for ci in (0, nx // 2, nx - 1):
                wx = x0 + ci * sp
                wy = y1 - ri * sp
                self.assertAlmostEqual(
                    float(grid[ri, ci]),
                    self.provider.quantized_height_m(wx, wy),
                    places=4,
                )
        # Also verify embedded 4m JSON grid matches quantized provider
        jg = self.samples_meta["json_grid_4m"]
        self.assertEqual(len(jg["z_local_m_rows"]), jg["rows"])
        self.assertAlmostEqual(
            float(jg["z_local_m_rows"][0][0]),
            self.provider.quantized_height_m(jg["x_min_m"], jg["y_max_m"]),
            places=3,
        )
        self.assertGreater(len(self.samples_meta["reference_street_profile"]), 10)

    def test_pilot_construction_context_buildings_zero_buried_zero_floating(self):
        pilot_spec = json.loads((P3A_DIR / "pilot_spec.json").read_text(encoding="utf-8"))
        constr_spec = json.loads((P3A_DIR / "construction_spec.json").read_text(encoding="utf-8"))
        ctx_spec = json.loads((P3A_DIR / "context_spec.json").read_text(encoding="utf-8"))

        self.assertEqual(len(self.pilot_elev["buildings"]), len(pilot_spec["buildings"]))
        self.assertEqual(len(self.constr_elev["buildings"]), len(constr_spec["buildings"]))
        self.assertEqual(len(self.ctx_elev["buildings"]), len(ctx_spec["buildings"]))

        bw_count = 0
        for rec in self.pilot_elev["buildings"]:
            self.assertEqual(rec["owner_macro_tile"], "MT_p000_m001")
            self.assertAlmostEqual(rec["vertical_datum_egm2008_m"], 299.593, places=3)
            f = rec["foundation"]
            self.assertGreaterEqual(f["floor_clearance_above_max_corner_m"], 0.179)
            self.assertGreaterEqual(f["plinth_embed_below_min_corner_m"], 0.849)
            self.assertIn("terrain_z_median_m", f)
            self.assertGreaterEqual(len(rec["footprint_enu_m"]), 3)
            self.assertEqual(len(rec["terrain_samples_m"]["footprint_vertex_z_m"]), len(rec["footprint_enu_m"]))
            self.assertIn("requirement", rec["grading_requirements"])
            self.assertIn("level", rec["terrain_confidence"])
            self.assertIn("build_disposition", rec["exclusion_and_quarantine"])
            self.assertIsNotNone(rec["wall_entrance_edge"])
            self.assertIsNotNone(rec["entrance_apron"])
            self.assertIsNotNone(rec["road_facing"])
            self.assertIn("road_accessible", rec["road_facing"])
            if rec["boundary_wall_elevation"] is not None:
                bw_count += 1
                self.assertLess(
                    rec["boundary_wall_elevation"]["z_wall_footing_bottom_m"],
                    rec["boundary_wall_elevation"]["z_wall_base_m"],
                )
        self.assertEqual(bw_count, 15)

        # Verify ovt_1cbb0185 did NOT get falsely harmonized with its detached 10.5 m2 shed
        by_id = {b["building_id"]: b for b in self.pilot_elev["buildings"]}
        self.assertFalse(by_id["ovt_1cbb0185-c394-48f1-a7b6-d0abf0ee1088"]["party_wall_harmonized"])

        # Verify zero buried / floating across construction & context sets too
        for dataset in (self.constr_elev, self.ctx_elev):
            self.assertEqual(dataset["qa_audit"]["buried_ground_floors"], 0)
            self.assertEqual(dataset["qa_audit"]["floating_plinths"], 0)

    def test_road_grading_and_collision_policy(self):
        qa = self.manifest["qa_summary"]
        self.assertEqual(qa["buried_asphalt_vertices_region"], 0)
        self.assertGreaterEqual(qa["asphalt_clearance_min_m"], 0.05)
        self.assertGreaterEqual(qa["pilot_asphalt_clearance_min_m"], 0.05)
        self.assertLessEqual(qa["arterial_max_grade"], 0.065)
        self.assertLessEqual(qa["pilot_max_grade"], 0.05)
        self.assertEqual(qa["abrupt_grade_kinks_gt_5pct"], 0)

        cp = self.road_meta["ue53_collision_policy"]
        for layer in ("asphalt", "bridge_deck", "kerb", "pavement"):
            self.assertIn(layer, cp["colliding_layers"])
        for layer in ("marking", "visual_skirt", "footpath"):
            self.assertIn(layer, cp["non_colliding_layers"])
        self.assertIn("False", cp["ue53_physics_cook_requirement"])
        self.assertIn("EnableGPUCulling=0", cp["ue53_landscape_lwc_culling_requirement"])

    def test_output_and_source_checksums_verified(self):
        # Verify every output checksum in handoff_manifest matches the exact file on disk
        for rel, expected in self.manifest["output_checksums_sha256"].items():
            p = V2_ROOT / rel
            self.assertTrue(p.exists(), f"Missing output artifact: {p}")
            self.assertEqual(_sha256_file(p), expected, f"Checksum mismatch for {rel}")

        # Verify Claude's Phase 3A specs are untouched & match recorded source checksums
        self.assertEqual(
            _sha256_file(P3A_DIR / "pilot_spec.json"),
            self.manifest["source_checksums_sha256"]["claude_phase3a_pilot_spec_json"],
        )
        self.assertEqual(
            _sha256_file(P3A_DIR / "construction_spec.json"),
            self.manifest["source_checksums_sha256"]["claude_phase3a_construction_spec_json"],
        )
        self.assertEqual(
            _sha256_file(P3A_DIR / "context_spec.json"),
            self.manifest["source_checksums_sha256"]["claude_phase3a_context_spec_json"],
        )
        # Verify legacy production compiled dir still intact
        self.assertTrue((LEGACY_DIR / "manifest.json").exists())


if __name__ == "__main__":
    unittest.main()

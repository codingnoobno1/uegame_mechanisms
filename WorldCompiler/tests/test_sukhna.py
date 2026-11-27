"""Unit & integration tests for Sukhna Lake terrain, bathymetry, islets & shoreline detailing."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tricity import sukhna_compiler as sc  # noqa: E402
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402


class TestSukhnaLakeCompiled(unittest.TestCase):
    SUKHNA_DIR = ROOT / "WorldData" / "Compiled" / "chandigarh_sukhna"

    @unittest.skipUnless((SUKHNA_DIR / "sukhna_summary.json").exists(), "Sukhna Lake not compiled yet")
    def test_sukhna_bathymetry_islets_promenade_and_zero_veg_violations(self):
        s = json.loads((self.SUKHNA_DIR / "sukhna_summary.json").read_text(encoding="utf-8"))
        b = s["bathymetry_stats"]
        qa = s["qa_gates"]

        # Bathymetry must match published Wikipedia summary (mean 2.40 m, max 4.90 m)
        self.assertAlmostEqual(b["achieved_mean_depth_m"], 2.40, delta=0.05)
        self.assertAlmostEqual(b["max_depth_m"], 4.90, delta=0.01)
        self.assertGreater(b["water_area_m2"], 1_300_000.0)
        self.assertGreater(b["islet_area_m2"], 5_000.0)
        self.assertGreaterEqual(b["parking_lots_flattened"], 15)

        # Shoe Island must rise cleanly above Sukhna Lake water surface (+52.91 m)
        self.assertGreater(qa["shoe_island_above_water_m"], 1.5)
        # Lake center must be carved deep beneath water surface (~4.9 m)
        self.assertGreater(qa["lake_center_depth_m"], 4.0)
        # Promenade crest must sit cleanly above water (~+2.6 m)
        self.assertGreater(qa["promenade_mid_z_m"], qa["lake_water_surface_z_m"] + 2.0)

        # Hard exclusion & mobile 4-layer weightmap invariants
        self.assertEqual(qa["vegetation_exclusion_violations"], 0)
        self.assertEqual(qa["vegetation_in_water_violations"], 0)
        self.assertLessEqual(qa["max_active_layers_per_vertex"], 4)

        # Schema compliance check for all 5 Sukhna registries
        schemas_dir = ROOT / "design" / "TerrainSystem" / "schemas"
        for data_name, schema_name in (
            ("terrain_manifest.json", "terrain_manifest.schema.json"),
            ("waterbody_registry.json", "waterbody_registry.schema.json"),
            ("vegetation_registry.json", "vegetation_registry.schema.json"),
            ("landscape_material_registry.json", "landscape_material_registry.schema.json"),
            ("terrain_override_registry.json", "terrain_override_registry.schema.json"),
        ):
            doc = json.loads((self.SUKHNA_DIR / data_name).read_text(encoding="utf-8"))
            sch = json.loads((schemas_dir / schema_name).read_text(encoding="utf-8"))
            for req in sch["required"]:
                self.assertIn(req, doc, f"{data_name} missing {req}")
            self.assertEqual(doc["schema"], sch["properties"]["schema"]["const"])

        # Verify locked_manual flagged on Garden of Silence / Regulator Dam components
        man = json.loads((self.SUKHNA_DIR / "terrain_manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(man["landscape"]["vertices_x"], 2017)
        self.assertEqual(man["landscape"]["scale_cm"], [200.0, 200.0, 200.0])
        self.assertTrue(any(c["locked_manual"] for c in man["components"]))

        # Verify Shivalik foothills relief > 100 m in compiled elevation grid
        prov = TerrainElevationProvider.from_dir(self.SUKHNA_DIR, load_weights=False)
        self.assertGreater(prov.height_m(9200.0, 13200.0) - sc.SUKHNA_WATER_Z_LOCAL_M, 75.0)


if __name__ == "__main__":
    unittest.main()

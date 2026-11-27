"""Unit & integration tests for TerrainElevationProvider and TerrainCompiler (M1)."""
import json
import math
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tricity import terrain_compiler as tc  # noqa: E402
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import (  # noqa: E402
    DEFAULT_Z_SCALE,
    TerrainElevationProvider,
    is_valid_ue_landscape_size,
    meters_to_u16,
    u16_to_meters,
)

FRAME = WorldFrame(30.641744, 76.738906)


class TestTerrainProvider(unittest.TestCase):
    def test_valid_ue_landscape_sizes(self):
        self.assertTrue(is_valid_ue_landscape_size(253, 63, 2))
        self.assertTrue(is_valid_ue_landscape_size(505, 63, 2))
        self.assertTrue(is_valid_ue_landscape_size(2017, 63, 2))
        self.assertTrue(is_valid_ue_landscape_size(4033, 63, 2))
        self.assertFalse(is_valid_ue_landscape_size(256, 63, 2))
        self.assertFalse(is_valid_ue_landscape_size(2000, 63, 2))
        self.assertTrue(is_valid_ue_landscape_size(127, 63, 2))
        self.assertFalse(is_valid_ue_landscape_size(128, 63, 2))

    def test_u16_quantization_step_and_range(self):
        # ZScale = 200.0 -> step = 200/12800 = 0.015625 m; max rounding error <= 0.0078125 m
        for z in (-500.0, -16.09, -6.59, 0.0, 52.91, 319.20, 500.0):
            h = meters_to_u16(z, DEFAULT_Z_SCALE)
            z2 = u16_to_meters(h, DEFAULT_Z_SCALE)
            self.assertLessEqual(abs(z2 - z), 0.00782, f"quantization error too large at z={z}")
        # Shivalik foothills (+319.2 m) must NOT clip at ZScale=200.0
        self.assertLess(meters_to_u16(319.2, DEFAULT_Z_SCALE), 65535)

    def test_north_south_orientation_and_ue_diagonal(self):
        # 2x2 grid: row 0 = North (y=10), row 1 = South (y=9)
        # z00=0, z10=10 (NE), z01=20 (SW), z11=30 (SE)
        arr = np.array([[0.0, 10.0], [20.0, 30.0]], dtype=np.float32)
        p = TerrainElevationProvider.from_numpy(arr, x_min=0.0, y_max=10.0, spacing_m=1.0)
        self.assertAlmostEqual(p.height_m(0.0, 10.0), 0.0, places=5)
        self.assertAlmostEqual(p.height_m(1.0, 10.0), 10.0, places=5)
        self.assertAlmostEqual(p.height_m(0.0, 9.0), 20.0, places=5)
        self.assertAlmostEqual(p.height_m(1.0, 9.0), 30.0, places=5)
        # Exact quad center lies on (0,0)-(1,1) diagonal -> (0 + 30)/2 = 15.0
        self.assertAlmostEqual(p.height_m(0.5, 9.5), 15.0, places=5)
        # Non-planar saddle tests diagonal split (0,0)->(1,1)
        saddle = np.array([[0.0, 10.0], [10.0, 0.0]], dtype=np.float32)
        ps = TerrainElevationProvider.from_numpy(saddle, x_min=0.0, y_max=10.0, spacing_m=1.0)
        # On (0,0)->(1,1) diagonal, height is 0.0!
        self.assertAlmostEqual(ps.height_m(0.5, 9.5), 0.0, places=5)
        # Upper-right triangle (fx=0.8, fy=0.2): z = 0 + 0.8*10 + 0.2*(0-10) = 6.0
        self.assertAlmostEqual(ps.height_m(0.8, 9.8), 6.0, places=5)

    def test_slope_and_normal_exact(self):
        # 45-degree ramp rising East: z = x
        xs = np.arange(5, dtype=np.float32)
        arr = np.tile(xs, (5, 1))
        p = TerrainElevationProvider.from_numpy(arr, x_min=0.0, y_max=4.0, spacing_m=1.0)
        self.assertAlmostEqual(p.slope_deg(2.3, 1.7), 45.0, places=3)
        nx, ny, nz = p.normal(2.3, 1.7)
        self.assertAlmostEqual(nx, -math.sqrt(0.5), places=4)
        self.assertAlmostEqual(ny, 0.0, places=4)
        self.assertAlmostEqual(nz, math.sqrt(0.5), places=4)


class TestTerrainCompilerAlgorithms(unittest.TestCase):
    def test_nodata_repair_and_threshold_guard(self):
        grid = np.full((20, 20), 10.0, dtype=np.float32)
        grid[5, 5] = np.nan
        grid[10, 10] = np.nan
        repaired, n = tc.repair_nodata(grid, np.isnan(grid), max_fraction=0.01)
        self.assertEqual(n, 2)
        self.assertTrue(np.all(np.isfinite(repaired)))
        self.assertAlmostEqual(float(repaired[5, 5]), 10.0, places=3)

        # > 1% nodata must raise ValueError
        bad = grid.copy()
        bad[:5, :5] = np.nan  # 25/400 = 6.25%
        with self.assertRaises(ValueError):
            tc.repair_nodata(bad, np.isnan(bad), max_fraction=0.01)

    def test_dsm_building_spike_suppression(self):
        # Flat bare earth at 0.0 m with a +10 m building DSM roof bump in center
        grid = np.zeros((65, 65), dtype=np.float32)
        grid[28:37, 28:37] = 10.0
        blds = [{"footprint": [(28.0, 37.0), (37.0, 37.0), (37.0, 28.0), (28.0, 28.0)]}]
        bare = tc.suppress_dsm_surface_artifacts(grid, buildings=blds, x_min=0.0, y_max=64.0, spacing_m=1.0)
        self.assertLess(float(np.max(bare)), 1.0, "DSM building artifact was not suppressed")

    def test_amity_plateau_override_flattens_to_zero(self):
        grid = np.full((65, 65), 4.5, dtype=np.float32)
        ov = {
            "operation": "flatten_plateau",
            "shape": {"type": "circle_local_m", "center_local_m": [0.0, 0.0], "radius_m": 15.0},
            "target_z_local_m": 0.0,
            "blend_width_m": 8.0,
            "blend_curve": "cosine",
        }
        out, mask = tc._apply_override(grid, ov, x_min=-32.0, y_max=32.0, spacing_m=1.0)
        self.assertTrue(np.allclose(out[mask], 0.0, atol=1e-5))
        self.assertAlmostEqual(float(out[0, 0]), 4.5, places=3)

    def test_weightmaps_4_layer_cap_and_sum_255(self):
        # 2x2 components of 14 quads -> 29x29
        dem = np.zeros((29, 29), dtype=np.float32)
        wm, max_v, comp_layers, _ = tc.generate_weightmaps(
            dem, x_min=0.0, y_max=28.0, spacing_m=1.0,
            components_x=2, components_y=2, comp_quads=14,
        )
        self.assertLessEqual(max_v, 4)
        for cl in comp_layers.values():
            self.assertLessEqual(len(cl), 4)
        total = sum(arr.astype(np.int32) for arr in wm.values())
        self.assertTrue(np.all(total == 255))


class TestRealTerrainLabDeterminism(unittest.TestCase):
    @unittest.skipUnless(
        (ROOT / "WorldData" / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif").exists(),
        "Copernicus GLO-30 DEM not cached",
    )
    def test_compile_terrain_lab_deterministic_and_schema_valid(self):
        import compile_terrain_lab as ctl

        tmp1 = tempfile.mkdtemp()
        tmp2 = tempfile.mkdtemp()
        try:
            s1, d1 = ctl.compile_terrain_lab(out_root=tmp1)
            s2, d2 = ctl.compile_terrain_lab(out_root=tmp2)
            self.assertEqual(s1["terrain_content_sha256"], s2["terrain_content_sha256"])
            self.assertEqual(s1["roads_3d_tile_shas"], s2["roads_3d_tile_shas"])
            self.assertEqual(s1["vegetation_tile_shas"], s2["vegetation_tile_shas"])
            self.assertEqual(s1["qa_gates"]["vegetation_exclusion_violations"], 0)
            self.assertGreaterEqual(s1["qa_gates"]["min_asphalt_clearance_m"], 0.015)
            self.assertGreaterEqual(s1["qa_gates"]["min_bridge_soffit_clearance_m"], 2.0)
            self.assertLessEqual(s1["qa_gates"]["max_active_layers_per_vertex"], 4)

            # Verify terrain_manifest.json required schema keys and TerrainElevationProvider round-trip
            man = json.loads((d1 / "terrain_manifest.json").read_text(encoding="utf-8"))
            schema = json.loads(
                (ROOT / "design" / "TerrainSystem" / "schemas" / "terrain_manifest.schema.json").read_text(encoding="utf-8")
            )
            for req in schema["required"]:
                self.assertIn(req, man)
            self.assertEqual(man["schema"], "tricity-terrain-manifest-v1")
            self.assertEqual(man["landscape"]["vertices_x"], 253)
            self.assertEqual(man["landscape"]["scale_cm"], [100.0, 100.0, 200.0])

            prov = TerrainElevationProvider.from_dir(d1)
            self.assertTrue(prov.is_in_bounds(-250.0, 500.0))
            self.assertEqual(len(prov.layer_weights(-250.0, 500.0)), 11)  # 10 layers + VegetationExclusionMask
        finally:
            shutil.rmtree(tmp1)
            shutil.rmtree(tmp2)


if __name__ == "__main__":
    unittest.main()

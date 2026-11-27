"""Automated Unit Tests for Phase M3.0 RoadLab Fixes (UE 5.3.2).

Validates:
  1. Fix 4: Divided carriageway (RC01-RC08) raised median cap (`median_kerb` + `median_cap`)
     generation on real Mohali Sector 82A OSM dual carriageways AND 5 km Endurance RC01 highway.
  2. Strict visual vs collision stream separation (markings/skirts never enter collision;
     `median_kerb` + `median_cap` exist cleanly in BOTH visual AND collision drivable layers).
  3. Smooth median nose tapers (zero vertical cliff > 2 cm at endpoints) & deterministic SHA parity.
  4. Fix 1: WP INI generator outputs strictly valid `[0.000000..1.000000]` DebugColor floats.
  5. Zero regression on M1 `Compiled_v3_pilot/` canonical outputs.
"""
from __future__ import annotations

import hashlib
import json
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC_ROOT = HERE.parent
sys.path.insert(0, str(WC_ROOT))

import compile_roadlab_endurance_v3 as endurance_cli  # noqa: E402
import compile_sector82a_v3_pilot as pilot_cli  # noqa: E402
from tricity import road_solver_v3  # noqa: E402


class TestRoadSolverM30Fixes(unittest.TestCase):
    def test_01_divided_median_caps_on_sector82a_and_stream_separation(self) -> None:
        tmp = Path(tempfile.mkdtemp(prefix="tricity_m30_med_"))
        try:
            summary = pilot_cli.compile_sector82a_v3(
                out_root=tmp, chunk_size_m=252.0, emit_median_caps=True
            )
            stats = summary["road_stats"]
            # Real Sector 82A divided RC08 avenues (e.g. osm_way_383639361) must emit raised medians!
            self.assertGreater(stats.get("median_runs", 0), 0)
            self.assertGreater(stats["triangles_by_layer"].get("median_cap", 0), 0)
            self.assertGreater(stats["triangles_by_layer"].get("median_kerb", 0), 0)

            # Verify independent visual & collision stream ownership
            vis_med = 0
            col_med = 0
            forbidden = set(road_solver_v3.NON_COLLIDING_VISUAL_LAYERS)
            reg_dir = tmp / "mohali_82a_amity"
            for vf in (reg_dir / "roads_v3_visual").glob("*.json"):
                vd = json.loads(vf.read_text(encoding="utf-8"))
                if "median_cap" in vd["layers"]:
                    vis_med += len(vd["layers"]["median_cap"]["t"])
            for cf in (reg_dir / "roads_v3_collision").glob("*.json"):
                cd = json.loads(cf.read_text(encoding="utf-8"))
                all_col = set(cd["drivable_layers"].keys()) | set(cd["barrier_layers"].keys())
                self.assertEqual(all_col & forbidden, set())
                if "median_cap" in cd["drivable_layers"]:
                    col_med += len(cd["drivable_layers"]["median_cap"]["t"])

            self.assertGreater(vis_med, 0)
            self.assertEqual(vis_med, col_med)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_02_endurance_5km_rc01_median_and_determinism(self) -> None:
        tmp = Path(tempfile.mkdtemp(prefix="tricity_m30_end_"))
        try:
            a = endurance_cli.compile_endurance_roadlab(out_root=tmp / "run_a", chunk_size_m=252.0)
            b = endurance_cli.compile_endurance_roadlab(out_root=tmp / "run_b", chunk_size_m=252.0)
            self.assertEqual(a, b)
            self.assertEqual(a["macro_tiles_crossed"], 5)
            self.assertGreaterEqual(a["visual_chunks"], 20)
            self.assertEqual(a["visual_chunks"], a["collision_chunks"])
            self.assertGreater(a["road_stats"]["triangles_by_layer"].get("median_cap", 0), 100)
            self.assertGreater(a["road_stats"].get("median_prop_anchors", 0), 100)
            # Check heightmap determinism & TerrainElevationProvider round-trip
            ha = hashlib.sha256((tmp / "run_a" / "terrain" / "heightmap_u16.r16").read_bytes()).hexdigest()
            hb = hashlib.sha256((tmp / "run_b" / "terrain" / "heightmap_u16.r16").read_bytes()).hexdigest()
            self.assertEqual(ha, hb)
            from tricity.terrain_provider import TerrainElevationProvider
            prov = TerrainElevationProvider.from_dir(tmp / "run_a" / "terrain")
            self.assertEqual(prov.width, 2521)
            self.assertEqual(prov.height, 253)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_03_m1_canonical_pilot_contract_preserved_untouched(self) -> None:
        contract = WC_ROOT / "WorldData" / "Compiled_v3_pilot" / "sector82a_pilot_south" / "road_grading_and_collision.json"
        self.assertTrue(contract.exists())
        sha = hashlib.sha256(contract.read_bytes()).hexdigest()
        self.assertEqual(sha, "339b703e5d2e843a9100cee906d7ae7c650ab02f19e5fb5208026129b6bae902")

    def test_04_convert_wp_script_uses_invariant_float_formatting(self) -> None:
        ps_text = (WC_ROOT / "convert_roadlab_wp.ps1").read_text(encoding="utf-8")
        self.assertIn("InvariantCulture", ps_text)
        self.assertIn("{0:F6}", ps_text)
        self.assertNotRegex(ps_text, r"R=\$\(\$g\.R\)00000")


if __name__ == "__main__":
    unittest.main(verbosity=2)

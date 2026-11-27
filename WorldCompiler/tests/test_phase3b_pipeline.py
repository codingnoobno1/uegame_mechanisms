"""Automated Unit Tests for Phase 3B Offline AssetPipeline & Safe Incremental Compiler."""
import json
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

from AssetPipeline.Scripts import pbr_processor
from tricity.incremental_compiler import (
    IncrementalJobManager,
    SharedUnrealLock,
    assert_path_unprotected,
)


class TestIncrementalCompilerAndLock(unittest.TestCase):
    def test_protected_paths_blocked(self):
        protected_samples = [
            Path(r"D:\uegame\amityhorror\WorldCompiler\ows_arch\pilot_spec.py"),
            Path(r"D:\uegame\amityhorror\WorldCompiler\design\OpenWorldStreaming\phase3a\pilot_spec.json"),
            Path(r"D:\uegame\amityhorror\Content\Tricity_UT\OWS_Phase3A\Maps\OWS_LODLab.umap"),
            Path(r"D:\uegame\amityhorror\Content\Tricity_UT\MasterWorld\Tricity_Master.umap"),
            Path(r"D:\uegame\amityhorror\amityhorror.uproject"),
        ]
        for p in protected_samples:
            with self.assertRaises(PermissionError):
                assert_path_unprotected(p)

    def test_atomic_lock_acquire_heartbeat_release(self):
        with tempfile.TemporaryDirectory() as td:
            lk_path = Path(td) / "TEST_UNREAL.lock"
            lk_a = SharedUnrealLock(owner="agent-a", lock_path=lk_path)
            lk_b = SharedUnrealLock(owner="agent-b", lock_path=lk_path)
            self.assertTrue(lk_a.acquire("test_run", "M18"))
            self.assertFalse(lk_b.acquire("competing_run", "M18"))
            lk_a.heartbeat(unreal_pid=None, progress_note="step_1")
            data = json.loads(lk_path.read_text(encoding="utf-8"))
            self.assertEqual(data["owner"], "agent-a")
            self.assertEqual(data["milestone"], "M18")
            self.assertFalse(lk_b.release())
            self.assertTrue(lk_a.release())
            self.assertFalse(lk_path.exists())

    def test_incremental_skip_dry_run_and_rollback(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            inp = root / "in.txt"
            out = root / "out.txt"
            inp.write_text("v1", encoding="utf-8")
            out.write_text("old_content", encoding="utf-8")
            mgr = IncrementalJobManager(state_path=root / "state.json")

            # Dry run does not modify out
            r_dry = mgr.run_job("j1", "mohali_82a_amity", "MT_p000_m001", [inp], [out], {"k": 1},
                                lambda: out.write_text("new", encoding="utf-8"), dry_run=True)
            self.assertEqual(r_dry["action"], "DRY_RUN_WOULD_EXECUTE")
            self.assertEqual(out.read_text(encoding="utf-8"), "old_content")

            # Crash triggers automatic rollback!
            def _boom():
                out.write_text("corrupt_partial", encoding="utf-8")
                raise RuntimeError("simulated_crash")
            with self.assertRaises(RuntimeError):
                mgr.run_job("j1", "mohali_82a_amity", "MT_p000_m001", [inp], [out], {"k": 1}, _boom)
            self.assertEqual(out.read_text(encoding="utf-8"), "old_content")

            # Real run executes once, then skips unchanged
            r1 = mgr.run_job("j1", "mohali_82a_amity", "MT_p000_m001", [inp], [out], {"k": 1},
                             lambda: out.write_text("clean_v1", encoding="utf-8"))
            self.assertEqual(r1["action"], "EXECUTED")
            r2 = mgr.run_job("j1", "mohali_82a_amity", "MT_p000_m001", [inp], [out], {"k": 1},
                             lambda: out.write_text("should_not_run", encoding="utf-8"))
            self.assertEqual(r2["action"], "SKIPPED_UNCHANGED")
            self.assertEqual(out.read_text(encoding="utf-8"), "clean_v1")

            # Safe delete verifies region + tile ownership
            with self.assertRaises(ValueError):
                mgr.safe_delete_owned_job_outputs("j1", "wrong_region", "MT_p000_m001", dry_run=False)
            dres = mgr.safe_delete_owned_job_outputs("j1", "mohali_82a_amity", "MT_p000_m001", dry_run=False)
            self.assertEqual(dres["deleted_count"], 1)
            self.assertFalse(out.exists())


class TestPBRProcessorAlgorithms(unittest.TestCase):
    def test_toroidal_seam_repair_and_directx_normal_dielectric(self):
        rng = np.random.default_rng(42)
        # Deliberately create a non-seamless gradient image
        yy, xx = np.mgrid[0:128, 0:128].astype(np.float32) / 128.0
        raw = np.stack([0.4 + 0.35 * xx, 0.4 + 0.25 * yy, 0.35 + 0.1 * rng.random((128, 128))], axis=-1).astype(np.float32)
        lr0, tb0 = pbr_processor.measure_seam_rms(raw)
        self.assertGreater(max(lr0, tb0), 0.20)

        flat = pbr_processor.flatten_illumination(raw)
        seam = pbr_processor.make_seamless_toroidal(flat)
        lr1, tb1 = pbr_processor.measure_seam_rms(seam)
        self.assertLess(max(lr1, tb1), 0.05)

        pbr = pbr_processor.derive_pbr_channels(
            seam, {"dielectric": True, "rough_range": [0.75, 0.90], "metallic": 0.0, "normal_strength": 1.4}, seamless=True
        )
        self.assertTrue(pbr["metrics"]["dielectric_verified"])
        self.assertEqual(pbr["metrics"]["metallic_max"], 0.0)
        self.assertLess(pbr["metrics"]["normal_unit_len_max_err"], 0.005)
        self.assertGreaterEqual(pbr["metrics"]["roughness_min"], 0.74)
        self.assertLessEqual(pbr["metrics"]["roughness_max"], 0.95)
        # ORM channels match AO, Roughness, Metallic
        self.assertTrue(np.allclose(pbr["orm"][:, :, 0], pbr["ao"]))
        self.assertTrue(np.allclose(pbr["orm"][:, :, 1], pbr["roughness"]))
        self.assertTrue(np.allclose(pbr["orm"][:, :, 2], pbr["metallic"]))


if __name__ == "__main__":
    unittest.main()

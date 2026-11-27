"""Unit tests for HydrologyCompiler, OSM multipolygons, and VegetationCompiler (M3 + M5)."""
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tricity import hydrology_compiler as hc  # noqa: E402
from tricity import vegetation_compiler as vc  # noqa: E402
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402
from tricity.validate_geodata import GeoData  # noqa: E402

FRAME = WorldFrame(30.641744, 76.738906)


def _ll(x, y):
    lon, lat, _ = FRAME.to_geo(x, y)
    return {"lon": lon, "lat": lat}


class TestHydrologyAndMultipolygons(unittest.TestCase):
    def test_pava_isotonic_monotonic_downhill(self):
        noisy = [10.0, 9.8, 11.2, 9.4, 9.5, 8.9, 9.3, 8.0]
        arc_s = [i * 10.0 for i in range(len(noisy))]
        cond = hc.isotonic_non_increasing(noisy, min_drop_per_m=0.001, arc_s=arc_s)
        for a, b in zip(cond, cond[1:]):
            self.assertLessEqual(b, a + 1e-9)

    def test_osm_multipolygon_with_island_ring_stitching(self):
        # Lake outer boundary split across 2 unordered/reversed ways + 1 inner island ring
        nodes = {
            1: (0, 0), 2: (100, 0), 3: (100, 100), 4: (0, 100),
            10: (40, 40), 11: (60, 40), 12: (60, 60), 13: (40, 60),
        }
        els = [{"type": "node", "id": k, **_ll(*v)} for k, v in nodes.items()]
        els += [
            {"type": "way", "id": 101, "nodes": [1, 2, 3]},
            {"type": "way", "id": 102, "nodes": [1, 4, 3]},  # reversed segment!
            {"type": "way", "id": 201, "nodes": [10, 11, 12, 13, 10]},
            {
                "type": "relation", "id": 8421510,
                "tags": {"type": "multipolygon", "natural": "water", "name": "Synthetic Sukhna"},
                "members": [
                    {"type": "way", "ref": 101, "role": "outer"},
                    {"type": "way", "ref": 102, "role": "outer"},
                    {"type": "way", "ref": 201, "role": "inner"},
                ],
            },
        ]
        tmp = tempfile.mkdtemp()
        try:
            p = Path(tmp) / "lake.json"
            p.write_text(json.dumps({"elements": els}), encoding="utf-8")
            gd = GeoData(p, FRAME)
            self.assertIn(8421510, gd.relations)
            outers, inners = gd.multipolygon(gd.relations[8421510])
            self.assertEqual(len(outers), 1)
            self.assertEqual(len(inners), 1)
            self.assertEqual(len(outers[0]), 4)
            self.assertEqual(len(inners[0]), 4)
        finally:
            shutil.rmtree(tmp)

    def test_river_carve_crossing_and_water_mesh_baking(self):
        # River running North->South from (0, 50) to (0, -50), road crossing East->West along y=0
        nodes = {1: (0, 55), 2: (0, 0), 3: (0, -55), 10: (-50, 0), 11: (50, 0)}
        els = [{"type": "node", "id": k, **_ll(*v)} for k, v in nodes.items()]
        els += [
            {"type": "way", "id": 500, "nodes": [1, 2, 3], "tags": {"waterway": "river"}},
            {"type": "way", "id": 600, "nodes": [10, 11], "tags": {"highway": "tertiary"}},
        ]
        tmp = tempfile.mkdtemp()
        try:
            p = Path(tmp) / "river.json"
            p.write_text(json.dumps({"elements": els}), encoding="utf-8")
            gd = GeoData(p, FRAME)
            # DEM gently sloping down North->South (y=+60 -> +2m, y=-60 -> -2m)
            ys = np.linspace(60.0, -60.0, 121, dtype=np.float32)
            base_dem = np.repeat((ys / 30.0)[:, None], 121, axis=1)
            pb = TerrainElevationProvider.from_numpy(base_dem, -60.0, 60.0, 1.0)
            roads = [{"id": "osm_way_600", "kind": "road", "highway": "tertiary", "width_m": 7.5,
                      "bridge": False, "points": [[-50.0, 0.0], [50.0, 0.0]]}]
            keep = lambda pt: -55.0 <= pt[0] <= 55.0 and -55.0 <= pt[1] <= 55.0  # noqa: E731
            hydro = hc.compile_hydrology("test_reg", gd, roads, base_dem, -60.0, 60.0, 1.0, 128, keep, pb)

            self.assertEqual(len(hydro["registry"]["waterbodies"]), 1)
            wb = hydro["registry"]["waterbodies"][0]
            self.assertTrue(wb["hydraulics"]["monotonic_downhill_verified"])
            self.assertEqual(wb["provenance"]["geometry"], "VERIFIED_OSM")
            self.assertEqual(wb["provenance"]["bathymetry_depth"], "SYNTHETIC_ESTIMATE")
            self.assertEqual(len(hydro["registry"]["crossings"]), 1)
            self.assertEqual(hydro["registry"]["crossings"][0]["crossing_type"], "bridge")
            # Channel carved downward at center (row=60, col=60)
            self.assertLess(float(hydro["carve_delta"][60, 60]), -2.5)
            # Water meshes must include vertex-baked uv & vc channels
            mesh_tiles = hydro["water_meshes"][wb["id"]]
            self.assertTrue(len(mesh_tiles) >= 1)
            sample_tile = next(iter(mesh_tiles.values()))
            self.assertEqual(len(sample_tile["v"]), len(sample_tile["vc"]))
            self.assertEqual(len(sample_tile["v"]), len(sample_tile["uv"]))
        finally:
            shutil.rmtree(tmp)


class TestVegetationCompiler(unittest.TestCase):
    def test_zero_exclusion_violations_and_determinism(self):
        # 101x101 flat area centered at (500, 500) -> outside Amity (0,0) r=230m
        dem = np.zeros((101, 101), dtype=np.float32)
        prov = TerrainElevationProvider.from_numpy(dem, x_min=450.0, y_max=550.0, spacing_m=1.0)
        blds = [{"id": "b1", "footprint": [(490, 490), (510, 490), (510, 510), (490, 510)]}]
        roads = [{"id": "r1", "kind": "road", "highway": "tertiary", "width_m": 8.0,
                  "points": [[450, 525], [550, 525]]}]
        lu = [{"id": "p1", "class": "park", "ring": [(455, 455), (485, 455), (485, 485), (455, 485)]}]

        v1 = vc.compile_vegetation("test_veg", prov, 450.0, 550.0, 101, 101, 1.0, 128,
                                   buildings=blds, roads=roads, landuse=lu)
        v2 = vc.compile_vegetation("test_veg", prov, 450.0, 550.0, 101, 101, 1.0, 128,
                                   buildings=blds, roads=roads, landuse=lu)

        self.assertEqual(json.dumps(v1["tiles"], sort_keys=True), json.dumps(v2["tiles"], sort_keys=True))
        self.assertGreater(v1["stats"]["total_instances"], 20)
        self.assertTrue(v1["registry"]["exclusion_policy"]["forbid_single_actor_per_instance"])

        # Zero instances inside exclusion mask (building +1.5m, road +1.0m)
        excl = v1["exclusion_mask_bool"]
        for tdata in v1["tiles"].values():
            for insts in tdata["species"].values():
                for inst in insts:
                    c = int(round(inst["x"] - 450.0))
                    r = int(round(550.0 - inst["y"]))
                    self.assertFalse(excl[r, c], f"Exclusion violation at {inst}")

    def test_amity_exclusion_blocks_all_vegetation(self):
        # 61x61 area centered RIGHT ON Amity origin (0, 0) -> 100% inside r=230m
        dem = np.zeros((61, 61), dtype=np.float32)
        prov = TerrainElevationProvider.from_numpy(dem, x_min=-30.0, y_max=30.0, spacing_m=1.0)
        v = vc.compile_vegetation("amity_check", prov, -30.0, 30.0, 61, 61, 1.0, 128)
        self.assertEqual(v["stats"]["total_instances"], 0)

    def test_compiled_lab_registries_conform_to_schemas(self):
        lab_dir = ROOT / "WorldData" / "Compiled" / "tricity_terrainlab_82a"
        if not (lab_dir / "terrain_manifest.json").exists():
            self.skipTest("Tricity_TerrainLab not compiled yet")
        schemas_dir = ROOT / "design" / "TerrainSystem" / "schemas"
        pairs = [
            ("terrain_manifest.json", "terrain_manifest.schema.json"),
            ("waterbody_registry.json", "waterbody_registry.schema.json"),
            ("vegetation_registry.json", "vegetation_registry.schema.json"),
            ("landscape_material_registry.json", "landscape_material_registry.schema.json"),
            ("terrain_override_registry.json", "terrain_override_registry.schema.json"),
        ]
        for data_name, schema_name in pairs:
            doc = json.loads((lab_dir / data_name).read_text(encoding="utf-8"))
            sch = json.loads((schemas_dir / schema_name).read_text(encoding="utf-8"))
            for req in sch["required"]:
                self.assertIn(req, doc, f"{data_name} missing required key {req}")
            self.assertEqual(doc["schema"], sch["properties"]["schema"]["const"])


if __name__ == "__main__":
    unittest.main()

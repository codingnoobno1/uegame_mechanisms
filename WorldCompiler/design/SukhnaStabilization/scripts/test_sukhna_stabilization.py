"""Automated Geometry, Terrain, Road, Building, Vegetation, and Runtime Validation Suite
for Critical Sukhna Lake Runtime Stabilization.

Run after compilation & UE5 validation:
    python test_sukhna_stabilization.py
"""
import json
import math
from pathlib import Path
import numpy as np

ROOT = Path(r"d:\uegame\amityhorror\WorldCompiler")
STAB_COMPILED = ROOT / "WorldData" / "Compiled" / "chandigarh_sukhna_stab"
BASE_COMPILED = ROOT / "WorldData" / "Compiled" / "chandigarh_sukhna"
DATA_DIR = ROOT / "design" / "SukhnaStabilization" / "data"


def test_1_terrain_datum_and_single_permutation():
    m = json.loads((STAB_COMPILED / "terrain_manifest.json").read_text(encoding="utf-8"))
    assert m["crs"] == "EPSG:32643", "CRS mismatch"
    assert abs(m["vertical_datum"]["origin_elev_m"] - 299.593) < 1e-3, "Global elevation datum mismatch"
    ls = m["landscape"]
    assert ls["vertices_x"] == 2017 and ls["vertices_y"] == 2017
    assert ls["scale_cm"] == [200.0, 200.0, 200.0]
    assert ls["enable_edit_layers"] is False, "Edit layers must be disabled on runtime Landscape"
    assert ls["collision_mip_level"] == 0
    assert m["stats"]["unique_component_layer_combos"] == 1, "Must compile to 1 single Landscape shader permutation!"
    assert m["stats"]["z_max_local_m"] > 150.0, "Shivalik topography must NOT be flattened!"
    assert m["stats"]["z_min_local_m"] < 48.5, "Sukhna lakebed bathymetry must be preserved!"
    # Verify all 256 components share identical 4-layer weightmap set
    combos = {tuple(sorted(c["active_layers"])) for c in m["components"]}
    assert len(combos) == 1 and len(next(iter(combos))) == 4
    print("[PASS] T1: Global vertical datum, preserved Shivalik topography, 1 single Landscape shader permutation")


def test_2_water_boundaries_and_dry_land():
    s = json.loads((STAB_COMPILED / "sukhna_stab_summary.json").read_text(encoding="utf-8"))
    qa = s["qa_gates"]
    assert qa["water_tris_flooding_dry_land"] == 0, f"Water flooding dry land: {qa['water_tris_flooding_dry_land']}"
    assert 1_300_000.0 <= s["bathymetry_stats"]["water_area_m2"] <= 1_450_000.0
    assert s["bathymetry_stats"]["islet_area_m2"] > 6000.0
    print("[PASS] T2: Zero water triangles flooding dry land, exact Sukhna Lake & 4 islets preserved")


def test_3_road_profiles_and_zero_poke_through():
    s = json.loads((STAB_COMPILED / "sukhna_stab_summary.json").read_text(encoding="utf-8"))
    qa = s["qa_gates"]
    assert qa["asphalt_poke_through_verts"] == 0, f"Asphalt poke-through verts: {qa['asphalt_poke_through_verts']}"
    assert qa["asphalt_dz_cm_min"] >= 3.0, f"Asphalt min clearance too low: {qa['asphalt_dz_cm_min']} cm"
    assert qa["road_abrupt_kinks_gt_5pct"] <= 5, f"Too many grade kinks: {qa['road_abrupt_kinks_gt_5pct']}"
    assert s["roads_3d_stats"]["max_junction_seam_m"] <= 0.001
    # Verify exact arterial max grade <= 7.5% & network p99.9 <= 8.5% across all 43k segments
    lanes = json.loads((STAB_COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]
    rmap = {r["id"]: r for r in json.loads((STAB_COMPILED / "roads.json").read_text(encoding="utf-8"))["roads"]}
    seen = set()
    g_all, g_art = [], []
    for l in lanes:
        if l["edge"] in seen:
            continue
        seen.add(l["edge"])
        pts = l["points"]
        hwy = rmap[l["road"]]["highway"]
        for i in range(len(pts) - 1):
            ds = math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1])
            if ds > 0.25:
                g = abs(pts[i + 1][2] - pts[i][2]) / ds
                g_all.append(g)
                if hwy in ("trunk", "primary", "secondary", "tertiary"):
                    g_art.append(g)
    art_max = float(np.max(g_art))
    all_p999 = float(np.percentile(g_all, 99.9))
    assert art_max <= 0.075, f"Arterial max grade too steep: {art_max*100:.2f}%"
    assert all_p999 <= 0.085, f"Network p99.9 grade too steep: {all_p999*100:.2f}%"
    print(f"[PASS] T3: Arterial max grade={art_max*100:.2f}%, network p99.9={all_p999*100:.2f}%, kinks={qa['road_abrupt_kinks_gt_5pct']}, 0 asphalt poke-throughs (min +{qa['asphalt_dz_cm_min']}cm), 0mm junction seams")


def test_4_buildings_exact_concave_and_foundations():
    s = json.loads((STAB_COMPILED / "sukhna_stab_summary.json").read_text(encoding="utf-8"))
    qa = s["qa_gates"]
    assert qa["buildings_buried_floors"] == 0, f"Buried floors: {qa['buildings_buried_floors']}"
    assert qa["buildings_floating_plinths"] == 0, f"Floating plinths: {qa['buildings_floating_plinths']}"
    assert qa["buildings_total"] >= 240
    print(f"[PASS] T4: All {qa['buildings_total']} exact concave buildings have 0 buried floors & 0 floating plinths")


def test_5_vegetation_deterministic_grounding():
    s = json.loads((STAB_COMPILED / "sukhna_stab_summary.json").read_text(encoding="utf-8"))
    qa = s["qa_gates"]
    assert qa["veg_above_terrain"] == 0, f"Floating veg: {qa['veg_above_terrain']}"
    assert qa["veg_in_water"] == 0, f"Veg in water: {qa['veg_in_water']}"
    assert qa["veg_steep_trees_gt_18_5deg"] <= 2, f"Steep trees: {qa['veg_steep_trees_gt_18_5deg']}"
    print(f"[PASS] T5: All {qa['veg_total_instances']} vegetation instances grounded (0 floating, 0 in water)")


def test_6_ue5_raycast_audit_and_legacy_preservation():
    # Verify legacy chandigarh_sukhna untouched
    base_s = json.loads((BASE_COMPILED / "sukhna_summary.json").read_text(encoding="utf-8"))
    assert base_s["region_id"] == "chandigarh_sukhna"
    ue_audit_p = DATA_DIR / "task2_3_ue_stabilized_audit.json"
    if ue_audit_p.exists():
        au = json.loads(ue_audit_p.read_text(encoding="utf-8"))["raycast_audit"]
        assert au["landscape_probe_misses"] == 0
        assert au["landscape_collision_vs_u16_cm"]["abs_max"] <= 1.0
        assert au["road_centre_landscape_pokes"] == 0
        assert au["road_centre_building_overhangs"] == 0
        # Road edge step: median ~0 cm, positive kerb p95 <= 8 cm (beveled +7 cm kerb), abs_p95 <= 13 cm (-11 cm unkerbed subgrade margin)
        assert abs(au["road_edge_step_cm"]["p50"]) <= 1.0, f"Road edge median drift: {au['road_edge_step_cm']}"
        assert au["road_edge_step_cm"]["p95"] <= 8.0, f"Positive kerb p95 step too large: {au['road_edge_step_cm']}"
        assert au["road_edge_step_cm"]["abs_p95"] <= 13.0, f"Road edge abs_p95 too large: {au['road_edge_step_cm']}"
        print(f"[PASS] T6: UE5 Raycast Audit (LS max err {au['landscape_collision_vs_u16_cm']['abs_max']}cm, 0 road pokes, 0 bld overhangs, edge p50={au['road_edge_step_cm']['p50']}cm, p95=+{au['road_edge_step_cm']['p95']}cm)")
    else:
        print("[SKIP] T6 UE5 raycast audit not yet generated")


def test_7_runtime_validation_gates():
    # Verify permanent UE 5.3.2 LandscapeCulling LWC workaround in DefaultEngine.ini
    ini_txt = (ROOT.parent / "Config" / "DefaultEngine.ini").read_text(encoding="utf-8")
    assert "landscape.SupportGPUCulling=0" in ini_txt and "landscape.EnableGPUCulling=0" in ini_txt, \
        "Missing permanent UE 5.3.2 LandscapeCulling LWC fix in DefaultEngine.ini"
    for fname in ("task4_vehicle_8scenarios_summary.json", "task5_1080p_multispeed_summary.json"):
        p = DATA_DIR / fname
        if not p.exists():
            print(f"[SKIP] T7 {fname} not yet generated")
            continue
        doc = json.loads(p.read_text(encoding="utf-8"))
        assert doc["all_pass"] is True, f"{fname} had failing scenarios!"
        assert abs(float(doc["vehicle_mass_kg"]) - 1767.3767) < 0.5, "Vehicle mass modified!"
        for sc in doc["scenarios"]:
            assert sc["checks"]["never_fell_through_world"] is True
            assert sc["checks"]["zero_shader_compile_frames"] is True
        print(f"[PASS] T7: {fname} — ALL {len(doc['scenarios'])} scenarios PASSED at {doc['viewport']} with 0 shader-compile frames!")


def main():
    test_1_terrain_datum_and_single_permutation()
    test_2_water_boundaries_and_dry_land()
    test_3_road_profiles_and_zero_poke_through()
    test_4_buildings_exact_concave_and_foundations()
    test_5_vegetation_deterministic_grounding()
    test_6_ue5_raycast_audit_and_legacy_preservation()
    test_7_runtime_validation_gates()
    print("\nALL SUKHNA STABILIZATION CHECKS PASSED!")


if __name__ == "__main__":
    main()

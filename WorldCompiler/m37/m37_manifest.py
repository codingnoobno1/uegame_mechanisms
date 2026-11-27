"""M3.7 reproducible generation manifest.
    python -I m37/m37_manifest.py   -> design/M37_ProductionCorridor/M37_GENERATION_MANIFEST.json
Lists every input (with SHA-256), profile versions, stage outputs (with SHA), Unreal maps/asset folders, which artefacts are git-tracked
and which are LOCAL-ONLY binaries (Content/, WorldData/ outputs, evidence images), the dependency graph and the reproduction commands.
"""
import hashlib
import json
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC = HERE.parent
ROOT = WC.parent


def sha(p):
    p = Path(p)
    return hashlib.sha256(p.read_bytes()).hexdigest() if p.exists() else None


def main():
    inputs = {
        "osm_snapshot": "WorldData/Raw/corridor_amity_sukhna/osm_corridor_arterials_landuse.json",
        "world_frame": "config/tricity_regions.json",
        "dem_heightmap": "WorldData/Compiled_v3_corridor/corridor_82a_sukhna/terrain/heightmap_u16.r16",
        "dem_manifest": "WorldData/Compiled_v3_corridor/corridor_82a_sukhna/terrain/terrain_manifest.json",
        "road_profiles": "tricity/road_v4/registry/road_profiles_v4.json",
        "marking_registry": "tricity/road_v4/registry/marking_registry_v1.json",
        "segments_m37": "tricity/road_v4/registry/segments_m37.json",
        "landscape_profile": "m37/profiles/landscape_profile_m37_v1.json",
        "vegetation_profile": "m37/profiles/vegetation_profile_m37_v1.json",
        "building_profile": "m37/profiles/building_profile_m37_v1.json",
        "build_configs": "m37/profiles/build_configs_m37.json",
        "clean_asphalt_source": "D:/uegame/amityhorror_build/M37/tex_export/T_Asphalt_Cracked_A.png",
    }
    rec = {"schema": "tricity-m37-generation-manifest-v1",
           "git": subprocess.run(["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip(),
           "inputs": {k: {"path": v, "sha256": sha(v if ":" in v else WC / v)} for k, v in inputs.items()},
           "profiles": {}, "configs": {}}
    for f in ("landscape_profile_m37_v1.json", "vegetation_profile_m37_v1.json", "building_profile_m37_v1.json"):
        d = json.loads((HERE / "profiles" / f).read_text(encoding="utf-8"))
        rec["profiles"][f] = {"id": d.get("id"), "version": d.get("version")}
    cfgs = json.loads((HERE / "profiles/build_configs_m37.json").read_text(encoding="utf-8"))["configs"]
    for name, c in cfgs.items():
        wd = WC / c["workdir"]
        if not (wd / "terrain/terrain_manifest.json").exists():
            continue
        segs = {}
        for s in c["segments"]:
            m = json.loads((WC / "WorldData/M37/Compiled_v4" / s / "manifest.json").read_text(encoding="utf-8"))
            segs[s] = {"content_sha256": m["content_sha256"], "chunks": len(m["chunks"]), "factory": m["factory"]}
        tm = json.loads((wd / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))
        vi = json.loads((wd / "vegetation/vegetation_index.json").read_text(encoding="utf-8"))
        bi = json.loads((wd / "buildings/buildings_index.json").read_text(encoding="utf-8"))
        rec["configs"][name] = {
            "map": c["map"], "segments": segs, "terrain_outputs_sha": tm["outputs_sha"], "terrain_stats": tm["stats"],
            "vegetation": {"cells": len(vi["cells"]), "instances": vi["total_instances"], "index_sha": sha(wd / "vegetation/vegetation_index.json"), "hedge_sha": vi["hedge_sha"]},
            "buildings": {"buildings": len(bi["buildings"]), "chunks": len(bi["chunks"]), "index_sha": sha(wd / "buildings/buildings_index.json")},
            "context_report_sha": sha(wd / "context/context_report.json"),
            "sector_interfaces_sha": sha(wd / "sector_interfaces.json")}
    rec["dependency_graph"] = {
        "V4 segment": ["osm_snapshot", "segments_m37", "road_profiles", "marking_registry", "v3 collision surface (elevation)"],
        "context": ["V4 segment footprints", "v3 visual/collision/foliage/building chunks"],
        "terrain": ["dem", "landscape_profile", "V4 segment (paved)", "context (legacy paved)", "OSM parks/water", "buildings (aprons)"],
        "vegetation (per cell x archetype)": ["vegetation_profile (that archetype)", "terrain heightmap + weightmaps", "V4 + legacy paved", "buildings", "kept props"],
        "hedge": ["vegetation_profile.median", "V4 median centreline/width", "V4 lamp anchors", "terrain/median surface"],
        "buildings (per 64 m cell)": ["building_profile", "registry footprints", "terrain heightmap", "paved (compound walls)"],
        "Unreal map": ["all of the above", "clean asphalt textures", "existing licensed assets (asset_library)"]}
    rec["incremental"] = {"offline": "per-cell / per-archetype / per-chunk hashes; m37/m37_incremental_test.py proves locality (data/M37_INCREMENTAL_TEST_*.json)",
                          "unreal": "NOT incremental: build_m37_ue.py rebuilds the whole map (slice ~2 min, corridor see build report)"}
    rec["tracked_in_git"] = ["WorldCompiler/m37/**/*.py|*.ps1|*.json (profiles, data reports)", "WorldCompiler/tricity/road_v4/compile_v4.py, validate_v4.py, registry/segments_m37.json",
                             "WorldCompiler/design/M37_ProductionCorridor/*.md"]
    rec["local_only_binaries"] = ["D:/uegame/amityhorror/Content/Tricity_UT/Experiments/M37/** (maps, meshes, materials, textures; Content is git-ignored)",
                                  "WorldCompiler/WorldData/M37/** (compiled V4 windows, terrain rasters, vegetation cells, building chunks; regenerable)",
                                  "D:/uegame/amityhorror_build/M37/** (texture exports, clean asphalt PNGs, captures, look-dev, logs)",
                                  "WorldCompiler/design/M37_ProductionCorridor/evidence/*.jpg (*.jpg is git-ignored)",
                                  "D:/uegame/TricityAssetExchange/requests/m37_production_corridor_requests.json (outside the repo)"]
    rec["reproduce"] = [
        "cd D:/uegame/amityhorror/WorldCompiler",
        "for s in PURV_M37_SLICE PURV_M37_S PURV_M37_N: .venv/Scripts/python.exe -I tricity/road_v4/compile_v4.py $s --out WorldData/M37/Compiled_v4",
        "(once) Unreal: run_m37_ue.ps1 -Script m37/probe_assets_ue.py -Label probe_assets -Done '\\[M37Probe\\] DONE' -Timed   # exports the asphalt scan",
        ".venv/Scripts/python.exe -I m37/m37_clean_asphalt.py",
        "for c in slice corridor: python -I m37/m37_world.py $c all; python -I m37/m37_vegetation.py $c; python -I m37/m37_buildings.py $c; python -I m37/m37_sector_interfaces.py $c; python -I m37/m37_views.py $c",
        "Unreal ($env:M37_CONFIG=slice|corridor): powershell -File m37/run_m37_ue.ps1 -Script <abs>/m37/build_m37_ue.py -Label build_<c> -Done '\\[M37\\] DONE'",
        "validation: python -I m37/m37_validate.py <c>; python -I m37/m37_incremental_test.py <c>",
        "captures: env M37_CAPTURE_MAP/M37_VIEWS/M37_OUT, run_m37_ue.ps1 -Script m37/capture_m37_ue.py -Timed"]
    rec["rollback"] = {"code": "git checkout feat/m36-road-factory-v4 (M3.7 lives on feat/m37-production-corridor); compile_v4.py original copy D:/uegame/amityhorror_build/M37/compile_v4.py.m36_backup",
                       "content": "delete /Game/Tricity_UT/Experiments/M37 (nothing outside it was written)", "data": "delete WorldCompiler/WorldData/M37"}
    out = WC / "design/M37_ProductionCorridor/M37_GENERATION_MANIFEST.json"
    out.write_text(json.dumps(rec, indent=1), encoding="utf-8")
    print("manifest written", out)


if __name__ == "__main__":
    main()

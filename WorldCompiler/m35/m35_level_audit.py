"""M35 Stage A - offline level audit (no Unreal needed; editor-only facts are marked for a later probe).

For every .umap under Content/Tricity_UT (+ newmaps): package path, size, mtime, World Partition evidence (external actor
packages), cook membership, and evidence from the package's name table (landscape, WP, portal, vehicles, PCG, HLOD, lights,
roads/buildings naming). Classifies each map into the M35 categories with the reason, and marks the maps M35 needs.
    python m35_level_audit.py  ->  WorldCompiler/m35/M35_LEVEL_REGISTRY.json + M35_LEVEL_AUDIT.md
"""
import json
import os
import re
from datetime import datetime

ROOT = "D:/uegame/amityhorror"
CONTENT = ROOT + "/Content"
OUT = os.path.dirname(os.path.abspath(__file__))
SCAN = ["Tricity_UT", "newmaps"]
TOKENS = {
    "landscape": [b"LandscapeStreamingProxy", b"LandscapeProxy", b"/Script/Landscape"],
    "world_partition": [b"WorldPartition", b"RuntimeHashSet", b"WorldPartitionRuntimeSpatialHash"],
    "hlod": [b"HLODLayer", b"WorldPartitionHLOD"],
    "portal": [b"TricityPortal", b"TricityBuildingInterior"],
    "vehicle": [b"WheeledVehiclePawn", b"SportsCar_Pawn", b"ChaosVehicle"],
    "player_start": [b"PlayerStart"],
    "directional_light": [b"DirectionalLight"],
    "sky": [b"SkyAtmosphere", b"SkyLight"],
    "pcg": [b"PCGComponent", b"/Script/PCG"],
    "instanced": [b"HierarchicalInstancedStaticMesh", b"InstancedStaticMeshComponent"],
    "game_mode_override": [b"DefaultGameMode"],
}


def cook_maps():
    txt = open(ROOT + "/Config/DefaultGame.ini", encoding="utf-8", errors="ignore").read()
    return set(re.findall(r'\+MapsToCook=\(FilePath="([^"]+)"\)', txt))


def classify(pkg, ev, size, ext):
    p = pkg.lower()
    name = pkg.rsplit("/", 1)[-1]
    if "/masterworld/tricity_master" in p:
        return 2, "Geographical master greybox (Sector 82A); extract selected actors / spawn environment"
    if "sukhnalake_realism" in p:
        return 1, "Sukhna destination environment (realism pass): reuse directly as destination content"
    if "sukhnalake" in p:
        return 3, "Sukhna variant: reuse assets only (realism map is the destination baseline)"
    if "roadlab_252m_m30_lgs2" in p:
        return 2, "Validated 252 m CollisionGrid + 504 m LGS2 proxy baseline: extract configuration/actors"
    if "/roadlab/" in p or "endurance" in p:
        return 4, "RoadLab variant / synthetic endurance or grid test: exclude from packaged game"
    if "/gameplaylabs/" in p or "/interiors/" in p or "_int_" in p or "eow_" in p or "upgrade" in p:
        return 5, "Experimental lab (portal / interiors / upgrade demo)"
    if "/simulation/" in p and ("vehiclelab" in p or "environmentlab" in p):
        return 5, "Test lab (vehicle / environment); reuse pawn + game mode classes only"
    if "materiallibrary" in p or "material" in p:
        return 4, "Material demonstration map: exclude"
    if "/newmaps/" in p:
        return 4, "Original Amity Horror level (not part of the M35 open-world drive): exclude from M35 package"
    if "ows_phase3a" in p or "phase3" in p or "pilot" in p:
        return 3, "OWS pilot content: reuse assets only"
    return 3, "Unclassified Tricity map: assets only until reviewed"


def main():
    cooked = cook_maps()
    rows = []
    for sub in SCAN:
        for dp, _, files in os.walk(os.path.join(CONTENT, sub)):
            for f in files:
                if not f.endswith(".umap"):
                    continue
                full = os.path.join(dp, f).replace("\\", "/")
                rel = full[len(CONTENT):-5]
                pkg = "/Game" + rel
                data = open(full, "rb").read()
                ev = {k: any(t in data for t in v) for k, v in TOKENS.items()}
                ext_dir = CONTENT + "/__ExternalActors__" + rel
                ext = sum(len(fs) for _, _, fs in os.walk(ext_dir)) if os.path.isdir(ext_dir) else 0
                ev["world_partition"] = ev["world_partition"] or ext > 0
                cat, why = classify(pkg, ev, len(data), ext)
                rows.append({
                    "map": f[:-5], "package": pkg, "size_kb": round(len(data) / 1024, 1),
                    "modified": datetime.fromtimestamp(os.path.getmtime(full)).isoformat(timespec="minutes"),
                    "external_actor_packages": ext, "in_MapsToCook": pkg in cooked, "evidence": ev,
                    "category": cat, "category_reason": why,
                    "required_in_m35_package": cat in (1, 2) and "_Src.umap" not in full,
                    "editor_probe_pending": ["geographical_bounds", "worldframe_origin", "road_collision", "lod_hlod_detail", "referenced_assets"],
                })
    rows.sort(key=lambda r: (r["category"], r["package"]))
    reg = {"schema": "m35-level-registry-v1", "generated": datetime.now().isoformat(timespec="seconds"),
           "categories": {"1": "reuse directly", "2": "extract and reuse selected actors", "3": "reuse assets only",
                          "4": "exclude from packaged build", "5": "experimental / synthetic test map"},
           "maps": rows}
    json.dump(reg, open(os.path.join(OUT, "M35_LEVEL_REGISTRY.json"), "w"), indent=1)
    md = ["# M35 Level Audit (Stage A, offline pass)", "",
          "Source: package name tables + external-actor folders (no Unreal). Bounds, WorldFrame origin, collision and LOD detail are",
          "marked `editor_probe_pending` and will be filled in by an editor probe. Nothing was deleted.", "",
          "| Cat | Map | WP ext. actors | Landscape | Vehicle | Portal | Cooked now | Reason |", "|---:|---|---:|:-:|:-:|:-:|:-:|---|"]
    for r in rows:
        e = r["evidence"]
        md.append("| %d | `%s` | %d | %s | %s | %s | %s | %s |" % (r["category"], r["package"], r["external_actor_packages"],
                  "Y" if e["landscape"] else "", "Y" if e["vehicle"] else "", "Y" if e["portal"] else "",
                  "Y" if r["in_MapsToCook"] else "", r["category_reason"]))
    counts = {}
    for r in rows:
        counts[r["category"]] = counts.get(r["category"], 0) + 1
    md += ["", "Totals by category: " + ", ".join("%s=%d" % (k, v) for k, v in sorted(counts.items())), ""]
    open(os.path.join(OUT, "M35_LEVEL_AUDIT.md"), "w", encoding="utf-8").write("\n".join(md) + "\n")
    print("maps:", len(rows), "by category:", counts)


if __name__ == "__main__":
    main()

"""PG_001 existing-asset discovery. Reads the project asset-registry inventory
(WorldCompiler/design/SukhnaLake/data/asset_inventory.csv, produced by asset_audit.py) and writes
manifests/existing_asset_candidates.json: per PG category, the matching project assets with real
Unreal paths, triangle counts, material slots and texture sizes. Read-only."""
import csv, json, re, collections
from pathlib import Path
HERE = Path(__file__).resolve().parent
INV = HERE.parent / "SukhnaLake" / "data" / "asset_inventory.csv"
rows = [r for r in csv.DictReader(open(INV, encoding="utf-8")) if "amityhorror" in r["source"]]
skip_pack = re.compile(r"^(Scene_RoadsideConstruction|Paragon|ParagonSevarog|ParagonGreystone|ParagonSparrow|ParagonSunWukong|FPWeapon|enemy)$")
rows = [r for r in rows if not skip_pack.match(r["pack"] or "")]
CATS = {
 # category: (classes, regex on name)
 "exterior_wall_materials": (("Material","MaterialInstanceConstant"), r"plaster|stucco|paint(?!ed_?line)|wall|facade|concrete_?wall|BlockWall"),
 "concrete": (("Material","MaterialInstanceConstant"), r"concrete|cement"),
 "brick": (("Material","MaterialInstanceConstant"), r"brick"),
 "paving": (("Material","MaterialInstanceConstant"), r"pave|paver|cobble|slab|pavement"),
 "floor_tiles": (("Material","MaterialInstanceConstant"), r"tile|marble|granite|terrazzo|travertin|slate_floor|floorpanel|polishedtile"),
 "wood": (("Material","MaterialInstanceConstant"), r"wood|plank|plywood|oak|walnut|pine|laminate"),
 "metal": (("Material","MaterialInstanceConstant"), r"metal|steel|iron|chrome|alumin|rust"),
 "glass": (("Material","MaterialInstanceConstant"), r"glass"),
 "plastic": (("Material","MaterialInstanceConstant"), r"plastic|rubber"),
 "fabric": (("Material","MaterialInstanceConstant"), r"fabric|cloth|leather|velvet|nylon"),
 "metal_gates": (("StaticMesh",), r"gate|fence"),
 "windows": (("StaticMesh",), r"window"),
 "doors": (("StaticMesh",), r"door"),
 "railings": (("StaticMesh",), r"rail"),
 "staircases": (("StaticMesh",), r"stair|step"),
 "beds": (("StaticMesh",), r"bed(?!_?lamp)(?!_?table)|matt?ress"),
 "cupboards": (("StaticMesh",), r"cupboard|cabinet|wardrobe|almirah|locker|shelf"),
 "desks_tables": (("StaticMesh",), r"desk|table"),
 "chairs": (("StaticMesh",), r"chair|stool|bench|sofa|armchair"),
 "ceiling_fans": (("StaticMesh",), r"ceiling_?fan|\bfan\b"),
 "ac_units": (("StaticMesh",), r"aircon|air_?condition|\bac_|_ac\b"),
 "water_tanks": (("StaticMesh",), r"water_?tank|tank"),
 "bathroom_fixtures": (("StaticMesh",), r"toilet|sink|basin|shower|tap|faucet|bucket|bathtub|geyser|mirror"),
 "kitchen_appliances": (("StaticMesh",), r"fridge|stove|oven|microwave|kitchen|cylinder|gas|barbecue|kettle|cooker"),
 "electrical": (("StaticMesh",), r"wire|meter|switch|socket|electric|cable|pole"),
 "pipes": (("StaticMesh",), r"pipe"),
 "lighting": (("StaticMesh",), r"lamp|light"),
 "plants_planters": (("StaticMesh",), r"planter|pot\b|plant"),
 "characters_scale": (("SkeletalMesh",), r"manny|quinn|mannequin"),
}
def tex_info(name_like):
    return None
out = {"source": str(INV), "note": "amityhorror project only; UE 5.4 Scene_RoadsideConstruction excluded (cannot load in 5.3).", "categories": {}}
for cat, (classes, pat) in CATS.items():
    hits = [r for r in rows if r["class"] in classes and re.search(pat, r["name"], re.I)]
    seen, items = set(), []
    for r in sorted(hits, key=lambda r: (r["pack"], r["name"])):
        if r["pkg"] in seen: continue
        seen.add(r["pkg"])
        it = {"path": r["pkg"], "pack": r["pack"], "class": r["class"]}
        for k in ("Triangles", "LODs", "NaniteEnabled", "ApproxSize", "Materials", "Parent", "BlendMode", "ShadingModel"):
            if r.get(k): it[k.lower()] = r[k]
        items.append(it)
    out["categories"][cat] = {"count": len(items), "items": items}
# texture resolutions per pack folder (helps judge material quality)
tex = collections.defaultdict(list)
for r in rows:
    if r["class"] == "Texture2D" and r.get("Dimensions"):
        tex[r["pack"]].append(r["Dimensions"])
out["texture_resolutions_by_pack"] = {p: dict(collections.Counter(v).most_common(4)) for p, v in tex.items()}
(HERE / "manifests").mkdir(exist_ok=True)
(HERE / "manifests" / "existing_asset_candidates.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
for cat, d in out["categories"].items():
    print(f"{cat:24s} {d['count']:4d}  " + ", ".join(i['path'].rsplit('/',1)[-1] + (f"({i.get('triangles')})" if i.get('triangles') else '') for i in d['items'][:8]))

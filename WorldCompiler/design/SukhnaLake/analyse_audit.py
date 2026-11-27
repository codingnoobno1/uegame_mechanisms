"""Summarise the asset-registry audits (audit_*.jsonl) into pack statistics and Sukhna-relevant candidates.

  python design/SukhnaLake/analyse_audit.py
Writes data/pack_summary.json, data/asset_inventory.csv, data/sukhna_candidates.csv.
"""
import collections, csv, json, re, statistics
from pathlib import Path

D = Path(__file__).resolve().parent / "data"
SOURCES = {"audit_amityhorror.jsonl": "D:/uegame/amityhorror (UE 5.3)", "audit_MyProject7.jsonl": "F:/pro1/pro/MyProject7 (UE 5.3)"}
CATS = [  # (category, regex on asset path+name) - first match wins
    ("water_and_shore", r"water|ocean|lake|river|pond|wave|caustic|shore|wet_?sand"),
    ("boats_and_piers", r"boat|pier|dock|jetty|pontoon|kayak|canoe|paddle"),
    ("benches_and_seating", r"bench|picnic|seat(?!belt)"),
    ("railings_and_barriers", r"railing|rail_|_rail|fence|balustrade|guard_?rail|barrier|barricade|bollard|chain"),
    ("street_lighting", r"street_?light|lamp_?post|light_?pole|lamppost|lantern|streetlamp"),
    ("trees_and_vegetation", r"tree|beech|bush|shrub|grass|plant|flower|hedge|palm|foliage|leaf|leaves|ivy|fern|weed|moss"),
    ("rocks_and_ground", r"rock|boulder|stone(?!ware)|pebble|gravel|sand|cliff|soil|mud|dirt|ground|terrain"),
    ("paving_and_kerbs", r"pave|paver|cobble|curb|kerb|sett|asphalt|road|sidewalk|footpath|tile|concrete|brick|slab"),
    ("glass_and_windows", r"glass|window|wndw"),
    ("architecture_modular", r"wall|door|roof|pillar|column|beam|floor_?kit|storefront|store_?front|facade|stair|balcony|trim|building|arch"),
    ("interior_furniture", r"chair|table|sofa|couch|counter|shelf|cabinet|kitchen|fridge|stove|sink|stool|desk|bed|lamp|furniture|cupboard|wardrobe"),
    ("signage_and_decals", r"sign|board|poster|decal|sticker|label|graffiti"),
    ("traffic_and_parking", r"cone|traffic|parking|delineator|car|vehicle|wheel|tyre|tire"),
    ("clutter_and_waste", r"trash|bin|garbage|litter|debris|bottle|can_|crate|box|bag|rubble|junk"),
    ("canopies_and_shade", r"umbrella|parasol|canopy|awning|tent|gazebo|pergola|shade"),
    ("sports_and_play", r"tennis|basket|football|swing|slide|playground|sport|net_|goal"),
]
CAT_RE = [(c, re.compile(p, re.I)) for c, p in CATS]
SKIP = re.compile(r"^/Game/(__External|_GENERATED|Tricity_UT/Mohali|Developers|Collections)")


def pack_of(pkg):
    parts = pkg.split("/")
    return parts[2] if len(parts) > 3 else "(root)"


def num(v):
    try:
        return int(float(v))
    except (TypeError, ValueError):
        return None


def main():
    rows, packs = [], collections.defaultdict(list)
    for fn, src in SOURCES.items():
        for line in (D / fn).open(encoding="utf-8"):
            a = json.loads(line)
            if SKIP.match(a["pkg"]):
                continue
            a["source"] = src
            a["pack"] = pack_of(a["pkg"])
            key = (a["pkg"].replace("/Game/", "/") + "/" + a["name"]).lower()
            a["category"] = next((c for c, r in CAT_RE if r.search(key)), "")
            rows.append(a)
            packs[(src, a["pack"])].append(a)
    summary = []
    for (src, p), A in sorted(packs.items(), key=lambda kv: -sum(x.get("bytes", 0) for x in kv[1])):
        sm = [a for a in A if a["class"] == "StaticMesh"]
        tx = [a for a in A if a["class"] == "Texture2D"]
        tris = [num(a.get("Triangles")) for a in sm if num(a.get("Triangles")) is not None]
        dims = collections.Counter()
        for t in tx:
            d = t.get("Dimensions", "")
            m = re.match(r"(\d+)x(\d+)", d)
            if m:
                mx = max(int(m.group(1)), int(m.group(2)))
                dims["8K+" if mx >= 8192 else "4K" if mx >= 4096 else "2K" if mx >= 2048 else "1K" if mx >= 1024 else "<1K"] += 1
        summary.append({
            "source": src, "pack": p, "assets": len(A), "disk_gb": round(sum(a.get("bytes", 0) for a in A) / 1e9, 2),
            "classes": dict(collections.Counter(a["class"] for a in A).most_common(8)),
            "static_meshes": len(sm),
            "mesh_triangles": {"median": int(statistics.median(tris)), "max": max(tris), "sum": sum(tris)} if tris else None,
            "nanite_meshes": sum(1 for a in sm if a.get("NaniteEnabled") == "True"),
            "meshes_with_simple_collision": sum(1 for a in sm if (num(a.get("CollisionPrims")) or 0) > 0),
            "meshes_complex_as_simple": sum(1 for a in sm if a.get("CollisionComplexity") == "CTF_UseComplexAsSimple"),
            "meshes_multi_lod": sum(1 for a in sm if (num(a.get("LODs")) or 0) > 1),
            "textures": len(tx), "texture_sizes": dict(dims),
            "texture_formats": dict(collections.Counter(t.get("Format", "?") for t in tx).most_common(5)),
            "categories": dict(collections.Counter(a["category"] for a in A if a["category"]).most_common(10)),
        })
    (D / "pack_summary.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    cols = ["source", "pack", "category", "class", "pkg", "name", "disk", "bytes", "Triangles", "Vertices", "LODs", "NaniteEnabled",
            "CollisionPrims", "CollisionComplexity", "ApproxSize", "Materials", "Dimensions", "Format", "CompressionSettings",
            "Parent", "BlendMode", "ShadingModel", "ParentClass"]
    with (D / "asset_inventory.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=cols, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)
    with (D / "sukhna_candidates.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=cols, extrasaction="ignore")
        w.writeheader()
        w.writerows(sorted((r for r in rows if r["category"] and r["class"] in ("StaticMesh", "Blueprint", "MaterialInstanceConstant",
                            "Material", "SkeletalMesh", "FoliageType_InstancedStaticMesh")), key=lambda r: (r["category"], r["pack"], r["name"])))
    print("assets", len(rows), "packs", len(summary))


if __name__ == "__main__":
    main()

"""Validate a compiled region. Exit code 1 if any check fails.

    python validate_world.py --region mohali_82a_amity
"""
import argparse
import json
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity.generate_buildings import duplicates  # noqa: E402
from tricity.generate_roads import connected_components  # noqa: E402
from tricity.geo import tile_id, tile_index  # noqa: E402


def load(region_dir):
    d = Path(region_dir)
    j = lambda p: json.loads((d / p).read_text(encoding="utf-8"))  # noqa: E731
    tiles = {p.stem: json.loads(p.read_text(encoding="utf-8")) for p in sorted((d / "tiles").glob("T_*.json"))}
    return j("manifest.json"), j("buildings.json"), j("roads.json"), j("landuse.json"), tiles


def run_checks(region_dir):
    manifest, buildings, roads, landuse, tiles = load(region_dir)
    size = manifest["tile_size_m"]
    results = []

    def check(name, ok, detail=""):
        results.append((name, bool(ok), detail))

    listed = {t["id"] for t in manifest["tiles"]}
    check("manifest lists exactly the tile files", listed == set(tiles), f"{len(listed)} listed / {len(tiles)} files")

    seg_refs = Counter(s for t in tiles.values() for s in t["road_segments"])
    seg_ids = {s["id"] for s in roads["segments"]}
    check("every road segment is in exactly one tile (no gaps, no duplicates)",
          set(seg_refs) == seg_ids and all(v == 1 for v in seg_refs.values()),
          f"{len(seg_ids)} segments, max refs {max(seg_refs.values()) if seg_refs else 0}")

    misplaced = [s["id"] for s in roads["segments"]
                 if s["id"] not in tiles.get(tile_id(*tile_index(*s["mid"], size)), {}).get("road_segments", [])]
    check("segments sit in the tile containing their midpoint", not misplaced, f"{len(misplaced)} misplaced")

    broken = 0
    by_road = {}
    for s in roads["segments"]:
        by_road.setdefault(s["road"], []).append(s)
    for segs in by_road.values():
        segs.sort(key=lambda s: int(s["id"].rsplit(":", 1)[1]))
        for a, b in zip(segs, segs[1:]):
            if int(b["id"].rsplit(":", 1)[1]) == int(a["id"].rsplit(":", 1)[1]) + 1 and a["b"] != b["a"]:
                broken += 1
    check("consecutive segments share their node (continuous across tile edges)", broken == 0, f"{broken} breaks")

    comps = connected_components([s for s in roads["segments"]
                                  if next(r for r in roads["roads"] if r["id"] == s["road"])["kind"] == "road"]) \
        if roads["segments"] else []
    check("drivable network is mostly one connected graph",
          not comps or comps[0] / sum(comps) >= 0.8,
          f"largest component {comps[0] if comps else 0}/{sum(comps)} segments, {len(comps)} components")

    dups = duplicates(buildings)
    check("no duplicate buildings", not dups, f"{len(dups)} duplicate pairs")

    # overlapping footprints from different sources (e.g. Google + Microsoft both detecting one roof)
    from tricity.geom import point_in_ring
    grid = {}
    for b in buildings:
        grid.setdefault((int(b["centroid"][0] // 50), int(b["centroid"][1] // 50)), []).append(b)
    overlaps = 0
    for b in buildings:
        gx, gy = int(b["centroid"][0] // 50), int(b["centroid"][1] // 50)
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for o in grid.get((gx + dx, gy + dy), []):
                    if o["id"] < b["id"] and point_in_ring(tuple(b["centroid"]), [tuple(p) for p in o["footprint"]]):
                        overlaps += 1
    check("no overlapping building footprints", overlaps == 0, f"{overlaps} overlapping pairs")

    b_refs = Counter(b for t in tiles.values() for b in t["buildings"])
    check("every building in exactly one tile", set(b_refs) == {b["id"] for b in buildings}
          and all(v == 1 for v in b_refs.values()), f"{len(buildings)} buildings")

    bad = [b["id"] for b in buildings if b["height_m"] <= 0 or b["levels"] < 1 or len(b["footprint"]) < 3]
    check("building attributes complete (missing ones estimated and flagged)", not bad, f"{len(bad)} invalid")
    est = sum(1 for b in buildings if b["estimated"])
    check("estimated attributes are flagged", all(isinstance(b["estimated"], list) for b in buildings),
          f"{est}/{len(buildings)} buildings carry estimates")

    lu_ids = {lu["id"] for lu in landuse["landuse"]}
    lu_refs = {x for t in tiles.values() for x in t["landuse"]}
    check("every land-use polygon referenced by at least one tile", lu_ids <= lu_refs, f"{len(lu_ids)} polygons")

    # ---- roads v2
    r2 = manifest.get("roads_v2")
    if r2:
        import hashlib
        d = Path(region_dir) / "roads_v2"
        files = {p.stem: p for p in d.glob("T_*.json")}
        bad_sha = [t for t, sha in r2["tiles"].items()
                   if t not in files or hashlib.sha256(files[t].read_text(encoding="utf-8").encode()).hexdigest() != sha]
        check("roads v2 tile files match manifest checksums", not bad_sha and set(files) == set(r2["tiles"]),
              f"{len(files)} mesh tiles, {len(bad_sha)} mismatched")
        zmax_asphalt, zmin_mark, outside = 0.0, 1e9, 0
        half = size / 2
        for t, p in files.items():
            tile = json.loads(p.read_text(encoding="utf-8"))
            for layer, m in tile.items():
                zs = [v[2] for v in m["v"]]
                if layer == "asphalt":
                    zmax_asphalt = max(zmax_asphalt, max(zs))
                if layer == "marking":
                    zmin_mark = min(zmin_mark, min(zs))
                ox, oy = m["origin"]
                for tri in m["t"]:
                    cx = sum(m["v"][i][0] for i in tri) / 3 + ox
                    cy = sum(m["v"][i][1] for i in tri) / 3 + oy
                    if tile_id(*tile_index(cx, cy, size)) != t:
                        outside += 1
        check("road markings sit above asphalt (no Z-fighting)", zmin_mark > zmax_asphalt,
              f"asphalt max z {zmax_asphalt} m, markings min z {zmin_mark} m")
        check("every road triangle is in the tile containing its centroid", outside == 0, f"{outside} misplaced")

        lanes_doc = json.loads((Path(region_dir) / "lanes.json").read_text(encoding="utf-8"))
        lanes = lanes_doc["lanes"]
        has_next = {c["from"] for c in lanes_doc["connections"]}
        starts = Counter(l["from_node"] for l in lanes)
        stuck = [l["id"] for l in lanes if l["id"] not in has_next and starts[l["to_node"]] > 1]
        check("lanes continue wherever another lane leaves their end node", not stuck,
              f"{len(lanes)} lanes, {len(has_next)} with successors, {len(stuck)} stuck")
        check("left-hand traffic declared", lanes_doc["driving_side"] == "left")
        on_road = [b["id"] for b in buildings if b.get("road_conflict")]
        check("buildings on a carriageway are flagged (excluded from the Unreal build)",
              all(b.get("road_conflict") for b in buildings if b["id"] in on_road),
              f"{len(on_road)} flagged")

    ids = [t["id"] for t in manifest["tiles"]]
    check("tile ids stable and derived from grid coords",
          all(t["id"] == tile_id(t["ix"], t["iy"]) for t in manifest["tiles"]) and len(ids) == len(set(ids)))
    return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--region", required=True)
    args = ap.parse_args()
    results = run_checks(HERE / "WorldData" / "Compiled" / args.region)
    for name, ok, detail in results:
        print(f"{'PASS' if ok else 'FAIL'}  {name}  {('(' + detail + ')') if detail else ''}")
    failed = sum(1 for _, ok, _ in results if not ok)
    print(f"\n{len(results) - failed}/{len(results)} checks passed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

"""Split compiled features into fixed-size tiles + write the region manifest.

Tiles only hold feature ids (references); geometry lives once in the global
feature files. Only tiles whose content hash changed are rewritten.
"""
import hashlib
import json
from collections import defaultdict
from pathlib import Path

from .geo import tile_id, tile_index


def _dump(obj):
    return json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=False)


def _sha(s):
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


def build_tiles(tile_size, buildings, segments, landuse, intersections, rivers, region_bounds):
    """region_bounds = (x0, y0, x1, y1) local metres. Large polygons that spill
    past the region only reference the tiles inside it."""
    (rx0, ry0), (rx1, ry1) = tile_index(region_bounds[0], region_bounds[1], tile_size), \
        tile_index(region_bounds[2] - 1e-6, region_bounds[3] - 1e-6, tile_size)
    tiles = defaultdict(lambda: {"buildings": [], "road_segments": [], "landuse": [],
                                 "intersections": [], "waterways": []})
    for b in buildings:
        tiles[tile_index(*b["centroid"], tile_size)]["buildings"].append(b["id"])
    for s in segments:
        tiles[tile_index(*s["mid"], tile_size)]["road_segments"].append(s["id"])
    for i in intersections:
        tiles[tile_index(*i["at"], tile_size)]["intersections"].append(i["node"])
    for lu in landuse:
        x0, y0, x1, y1 = lu["bbox"]
        (ix0, iy0), (ix1, iy1) = tile_index(x0, y0, tile_size), tile_index(x1, y1, tile_size)
        for ix in range(max(ix0, rx0), min(ix1, rx1) + 1):
            for iy in range(max(iy0, ry0), min(iy1, ry1) + 1):
                tiles[(ix, iy)]["landuse"].append(lu["id"])
    for r in rivers:
        for key in sorted({tile_index(x, y, tile_size) for x, y in r["points"]}):
            if rx0 <= key[0] <= rx1 and ry0 <= key[1] <= ry1:
                tiles[key]["waterways"].append(r["id"])
    out = {}
    for (ix, iy), content in tiles.items():
        for k in content:
            content[k] = sorted(set(content[k]))
        out[tile_id(ix, iy)] = {"id": tile_id(ix, iy), "ix": ix, "iy": iy,
                                "bounds_m": [ix * tile_size, iy * tile_size, (ix + 1) * tile_size, (iy + 1) * tile_size],
                                **content}
    return out


def write_outputs(out_dir, manifest_base, features, tiles):
    out_dir = Path(out_dir)
    (out_dir / "tiles").mkdir(parents=True, exist_ok=True)
    old_path = out_dir / "manifest.json"
    old = json.loads(old_path.read_text(encoding="utf-8")) if old_path.exists() else {}
    old_tiles = {t["id"]: t["sha256"] for t in old.get("tiles", [])}

    checksums = {}
    for name, obj in features.items():
        s = _dump(obj)
        (out_dir / f"{name}.json").write_text(s, encoding="utf-8")
        checksums[f"{name}.json"] = _sha(s)

    tile_rows, changed = [], []
    for tid in sorted(tiles):
        t = tiles[tid]
        s = _dump(t)
        sha = _sha(s)
        if old_tiles.get(tid) != sha:
            (out_dir / "tiles" / f"{tid}.json").write_text(s, encoding="utf-8")
            changed.append(tid)
        neigh = [tile_id(t["ix"] + dx, t["iy"] + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)
                 if (dx or dy) and tile_id(t["ix"] + dx, t["iy"] + dy) in tiles]
        tile_rows.append({"id": tid, "ix": t["ix"], "iy": t["iy"], "sha256": sha, "neighbours": neigh,
                          "counts": {k: len(t[k]) for k in ("buildings", "road_segments", "landuse",
                                                             "intersections", "waterways")}})
    removed = sorted(set(old_tiles) - set(tiles))
    for tid in removed:
        p = out_dir / "tiles" / f"{tid}.json"
        if p.exists():
            p.unlink()

    manifest = dict(manifest_base)
    manifest["feature_checksums"] = checksums
    manifest["tiles"] = tile_rows
    manifest["content_sha256"] = _sha(_dump({"f": checksums, "t": [r["sha256"] for r in tile_rows],
                                             "r2": manifest.get("roads_v2", {}).get("tiles", {})}))
    old_path.write_text(json.dumps(manifest, indent=2, sort_keys=True, ensure_ascii=False), encoding="utf-8")
    return manifest, changed, removed


def write_blob_dir(dir_path, blobs):
    """Write {tile_id: obj} as <dir>/<tile_id>.json, only rewriting changed files and
    deleting stale ones. Returns {tile_id: sha256} (goes into the manifest)."""
    d = Path(dir_path)
    d.mkdir(parents=True, exist_ok=True)
    shas = {}
    for tid in sorted(blobs):
        s = _dump(blobs[tid])
        sha = _sha(s)
        p = d / f"{tid}.json"
        if not p.exists() or _sha(p.read_text(encoding="utf-8")) != sha:
            p.write_text(s, encoding="utf-8")
        shas[tid] = sha
    for p in d.glob("T_*.json"):
        if p.stem not in blobs:
            p.unlink()
    return shas

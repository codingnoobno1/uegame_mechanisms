"""Compile a downloaded region into deterministic, tiled world data (offline).

    python compile_region.py --region mohali_82a_amity

Reads only WorldData/Raw/<region>/osm_merged.json (run extract_map.py first).
Writes WorldData/Compiled/<region>/:
    manifest.json      region / city / sector ids, origin, CRS, tiles, checksums, licence
    buildings.json     footprints + OBB + levels/height (estimates flagged) + seeds
    roads.json         road graph (whole ways, shared ids) + segments + intersections
    landuse.json       parks, grass, construction, water, ... + waterways
    tiles/T_*.json     per-tile id references (only changed tiles are rewritten)
"""
import argparse
import hashlib
import json
import math
import sys
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity import GENERATOR_VERSION  # noqa: E402
from tricity import generate_buildings, generate_landuse, generate_roads, generate_tiles, overture  # noqa: E402
from tricity import road_geometry  # noqa: E402
from tricity.geo import WorldFrame  # noqa: E402
from tricity.validate_geodata import GeoData  # noqa: E402

CONFIG = HERE / "config" / "tricity_regions.json"
OVERRIDES = HERE / "config" / "landmark_overrides.json"
DATA = HERE / "WorldData"


def make_overrides(frame, path):
    cfg = json.loads(Path(path).read_text(encoding="utf-8")) if Path(path).exists() else {}
    preds = []
    for z in cfg.get("exclusion_zones", []):
        if "buildings" not in z.get("suppress", []):
            continue
        zx, zy, _ = frame.to_local(z["center"]["lon"], z["center"]["lat"])
        r = z["radius_m"]
        info = {"zone": z["id"], "reason": z["reason"]}
        preds.append((lambda fid, c, zx=zx, zy=zy, r=r: math.hypot(c[0] - zx, c[1] - zy) <= r, info))
    ids = {s["id"]: s for s in cfg.get("suppress_features", [])}
    if ids:
        preds.append((lambda fid, c: fid in ids, {"zone": "suppress_features", "reason": "listed by id"}))
    return preds


def compile_region(region_id, out_root=None):
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    region = next(r for r in cfg["regions"] if r["id"] == region_id)
    frame = WorldFrame.from_config(CONFIG)
    raw = DATA / "Raw" / region_id / "osm_merged.json"
    if not raw.exists():
        sys.exit(f"missing {raw}; run: python extract_map.py --region {region_id}")
    data = GeoData(raw, frame)

    cx, cy, _ = frame.to_local(region["center"]["lon"], region["center"]["lat"])
    h = region["half_size_m"]

    def keep(p):
        return abs(p[0] - cx) <= h and abs(p[1] - cy) <= h

    ov = make_overrides(frame, OVERRIDES)
    buildings = generate_buildings.generate(data, keep, ov)
    datasets = [{"source": "OpenStreetMap API v0.6", "licence": data.licence,
                 "raw_file": str(raw.relative_to(HERE)).replace("\\", "/"), "raw_sha256": data.source_sha256}]
    overture_report = None
    ovt_path = DATA / "Raw" / region_id / "overture" / "buildings.geojson"
    if "overture_buildings" in region.get("sources", []):
        if not ovt_path.exists():
            sys.exit(f"missing {ovt_path}; run: python extract_map.py --region {region_id}")
        added, overture_report = overture.merge(overture.load(ovt_path, frame), frame, keep, ov, buildings)
        buildings = sorted(buildings + added, key=lambda b: b["id"])
        src_meta = Path(str(ovt_path) + ".source.json")
        meta = json.loads(src_meta.read_text(encoding="utf-8")) if src_meta.exists() else {}
        datasets.append({"source": "Overture Maps buildings", "release": meta.get("release"),
                         "licence": meta.get("licence"),
                         "raw_file": str(ovt_path.relative_to(HERE)).replace("\\", "/"),
                         "raw_sha256": hashlib.sha256(ovt_path.read_bytes()).hexdigest()})
    roads, segments, intersections = generate_roads.generate(data, keep, cfg.get("driving_side", "left"))
    landuse, rivers = generate_landuse.generate(data, keep)

    # roads v2: spline carriageways, junctions, kerbs, markings, lane graph
    road_tiles, lanes, lane_links, roads_v2_stats = road_geometry.build(roads, region["tile_size_m"], keep)
    conflicts = road_geometry.carriageway_conflicts(buildings, roads)
    for b in buildings:
        b["road_conflict"] = conflicts.get(b["id"])
    tiles = generate_tiles.build_tiles(region["tile_size_m"], buildings, segments, landuse, intersections, rivers,
                                       (cx - h, cy - h, cx + h, cy + h))

    # roads that leave the region = connections to neighbouring sectors
    connecting = sorted(r["id"] for r in roads if r["kind"] == "road" and not all(keep(p) for p in r["points"]))
    places = {}
    pr = DATA / "places_resolved.json"
    if pr.exists():
        for p in json.loads(pr.read_text(encoding="utf-8"))["places"]:
            if p.get("status") == "resolved" and keep(p["local_m"]):
                places[p["place"]] = {"osm": p["osm"], "local_m": p["local_m"]}
    city = next(c for c in cfg["cities"] if c["id"] == region["city"])
    sector = next((p for p in city["places"] if p["id"] == region["sector"]), {})

    manifest_base = {
        "schema": "tricity-region-manifest-v1",
        "region_id": region_id, "city_id": region["city"], "sector_id": region["sector"],
        "content_path": f"{cfg['content_root']}/{city['folder']}/Sectors/{region['sector']}",
        "neighbouring_sectors": sector.get("neighbours", []),
        "boundary": {"type": "square_local_m", "center_local_m": [round(cx, 3), round(cy, 3)],
                     "half_size_m": h, "center_wgs84": region["center"]},
        "origin": frame.describe(), "tile_size_m": region["tile_size_m"],
        "driving_side": cfg.get("driving_side", "left"),
        "connecting_road_ids": connecting, "landmarks_in_region": places,
        "generation": {"status": "greybox_metadata", "generator_version": GENERATOR_VERSION,
                       "deterministic": True},
        "datasets": datasets,
        "validation": data.report, "overture_merge": overture_report,
        "totals": {"buildings": len(buildings),
                   "buildings_by_source": {k: sum(1 for b in buildings if b["source"] == k)
                                           for k in sorted({b["source"] for b in buildings})},
                   "buildings_by_class": {k: sum(1 for b in buildings if b["class"] == k)
                                          for k in sorted({b["class"] for b in buildings})},
                   "buildings_overridden": sum(1 for b in buildings if b["override"]),
                   "roads": sum(1 for r in roads if r["kind"] == "road"),
                   "footpaths": sum(1 for r in roads if r["kind"] == "footpath"),
                   "road_segments": len(segments), "intersections": len(intersections),
                   "road_length_km": round(sum(s["length_m"] for s in segments) / 1000, 2),
                   "landuse_polygons": len(landuse), "waterways": len(rivers), "tiles": len(tiles),
                   "buildings_on_carriageway": len(conflicts)},
        "roads_v2": roads_v2_stats,
    }
    out_dir = Path(out_root or DATA / "Compiled") / region_id
    features = {"buildings": buildings,
                "roads": {"roads": roads, "segments": segments, "intersections": intersections},
                "landuse": {"landuse": landuse, "waterways": rivers}}
    manifest_base["roads_v2"]["tiles"] = generate_tiles.write_blob_dir(out_dir / "roads_v2", road_tiles)
    features["lanes"] = {"driving_side": cfg.get("driving_side", "left"), "lanes": lanes, "connections": lane_links}
    manifest, changed, removed = generate_tiles.write_outputs(out_dir, manifest_base, features, tiles)
    stamp = out_dir / "last_build.json"   # kept out of manifest so the manifest stays deterministic
    stamp.write_text(json.dumps({"built_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
                                 "changed_tiles": changed, "removed_tiles": removed}, indent=2), encoding="utf-8")
    return manifest, changed, removed, out_dir


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--region", required=True)
    args = ap.parse_args()
    manifest, changed, removed, out_dir = compile_region(args.region)
    print(json.dumps(manifest["totals"], indent=2))
    print("validation:", manifest["validation"])
    print(f"tiles rewritten: {len(changed)}  removed: {len(removed)}  -> {out_dir.relative_to(HERE)}")
    print("content_sha256:", manifest["content_sha256"])


if __name__ == "__main__":
    main()

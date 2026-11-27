"""Download openly licensed map data ONCE and keep it locally.

    python extract_map.py --region mohali_82a_amity     # OSM data for a region
    python extract_map.py --places                       # resolve sector/spot coordinates
    python extract_map.py --region ... --refresh         # force re-download

Sources
  * OpenStreetMap API v0.6 `map` call (bbox, chunked). Used instead of Overpass /
    OSMnx because the public Overpass servers timed out from this machine; the
    API worked. Data (c) OpenStreetMap contributors, ODbL 1.0.
  * Nominatim (OSM geocoder) for sector / landmark coordinates, 1 request/s.

Raw responses are stored unmodified under WorldData/Raw/ with a source record
(URL, time, licence, SHA-256). Later stages read only these files, so the
region never has to be requested from the internet again.
No Google Maps data is used or scraped.
"""
import argparse
import hashlib
import json
import math
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity.geo import WorldFrame  # noqa: E402

CONFIG = HERE / "config" / "tricity_regions.json"
DATA = HERE / "WorldData"
USER_AGENT = "TricityWorldCompiler/0.1 (offline game-world builder)"
OSM_API = "https://api.openstreetmap.org/api/0.6/map.json?bbox={w:.6f},{s:.6f},{e:.6f},{n:.6f}"
NOMINATIM = "https://nominatim.openstreetmap.org/search?"
LICENCE = {"name": "Open Database License 1.0", "url": "https://opendatacommons.org/licenses/odbl/1-0/",
           "attribution": "(c) OpenStreetMap contributors"}
CHUNK_DEG = 0.012          # ~1.3 km chunks keep each API call well under its 50k-node limit
EDGE_PAD_M = 100           # pull a margin so ways crossing the region edge come in whole


def http_get(url, retries=3, timeout=120):
    last = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return r.read()
        except (urllib.error.URLError, TimeoutError, OSError) as exc:
            last = exc
            time.sleep(2 * (attempt + 1))
    raise RuntimeError(f"GET failed after {retries} tries: {url}\n  {last}")


def write_raw(path, payload, url):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(payload)
    meta = {"url": url, "retrieved_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
            "bytes": len(payload), "sha256": hashlib.sha256(payload).hexdigest(), "licence": LICENCE}
    path.with_suffix(path.suffix + ".source.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
    return meta


def region_bbox(frame, region):
    """Region square in local metres -> padded lon/lat bbox (w, s, e, n)."""
    c = region["center"]
    cx, cy, _ = frame.to_local(c["lon"], c["lat"])
    h = region["half_size_m"] + EDGE_PAD_M
    lons, lats = [], []
    for dx in (-h, h):
        for dy in (-h, h):
            lon, lat, _ = frame.to_geo(cx + dx, cy + dy)
            lons.append(lon)
            lats.append(lat)
    return min(lons), min(lats), max(lons), max(lats)


def chunks(w, s, e, n):
    nx = max(1, math.ceil((e - w) / CHUNK_DEG))
    ny = max(1, math.ceil((n - s) / CHUNK_DEG))
    for i in range(nx):
        for j in range(ny):
            yield (i, j), (w + (e - w) * i / nx, s + (n - s) * j / ny,
                           w + (e - w) * (i + 1) / nx, s + (n - s) * (j + 1) / ny)


def extract_region(cfg, frame, region_id, refresh):
    region = next((r for r in cfg["regions"] if r["id"] == region_id), None)
    if region is None:
        sys.exit(f"unknown region '{region_id}'. Known: {[r['id'] for r in cfg['regions']]}")
    raw_dir = DATA / "Raw" / region_id / "osm_api"
    bbox = region_bbox(frame, region)
    print(f"region {region_id}: bbox w={bbox[0]:.5f} s={bbox[1]:.5f} e={bbox[2]:.5f} n={bbox[3]:.5f}")

    merged, files = {}, []
    for (i, j), (w, s, e, n) in chunks(*bbox):
        path = raw_dir / f"chunk_{i}_{j}.json"
        url = OSM_API.format(w=w, s=s, e=e, n=n)
        if path.exists() and not refresh:
            print(f"  chunk {i},{j}: cached")
        else:
            print(f"  chunk {i},{j}: downloading ...", flush=True)
            write_raw(path, http_get(url), url)
            time.sleep(1)
        files.append(path.name)
        for el in json.loads(path.read_text(encoding="utf-8"))["elements"]:
            key = (el["type"], el["id"])
            if key not in merged or el.get("version", 0) > merged[key].get("version", 0):
                merged[key] = el

    out = DATA / "Raw" / region_id / "osm_merged.json"
    elements = sorted(merged.values(), key=lambda e: ({"node": 0, "way": 1, "relation": 2}[e["type"]], e["id"]))
    payload = json.dumps({"region": region_id, "bbox_wsen": bbox, "chunks": files,
                          "licence": LICENCE, "elements": elements}, separators=(",", ":"))
    out.write_text(payload, encoding="utf-8")
    counts = {t: sum(1 for e in elements if e["type"] == t) for t in ("node", "way", "relation")}
    print(f"merged -> {out.relative_to(HERE)}  {counts}")


def expected_tokens(place):
    """Words the matched OSM name must contain. Sectors: 'Sector 66' exactly."""
    if place.get("match"):
        return place["match"]
    if place["kind"] == "sector":
        return ["Sector " + place["id"].split("_", 1)[1].lstrip("0")]
    return [place["id"]]


def name_matches(hit, tokens):
    # Compare against the feature's own name (first part of display_name),
    # not the whole address, so 'Sector 62, ... Sector 66 Road' can't pass.
    own = (hit.get("name") or hit["display_name"].split(",")[0]).lower()
    for t in tokens:
        t = t.lower()
        if t.startswith("sector "):
            if own.replace("sector-", "sector ").split() [:2] == t.split():
                return True
        elif t in own:
            return True
    return False


def extract_overture(cfg, frame, region_id, refresh):
    """Overture Maps buildings (Google Open Buildings + Microsoft ML + OSM, conflated).
    Needs the official CLI in WorldCompiler/.venv (pip install overturemaps).
    Saved as GeoJSON so the compiler itself stays dependency-free."""
    import subprocess
    region = next(r for r in cfg["regions"] if r["id"] == region_id)
    out = DATA / "Raw" / region_id / "overture" / "buildings.geojson"
    if out.exists() and not refresh:
        print(f"overture buildings: cached ({out.relative_to(HERE)})")
        return
    cli = HERE / ".venv" / ("Scripts/overturemaps.exe" if sys.platform == "win32" else "bin/overturemaps")
    if not cli.exists():
        sys.exit("overturemaps CLI not found. Create it with:\n"
                 "  python -m venv .venv && .venv\\Scripts\\python -m pip install overturemaps")
    w, s, e, n = region_bbox(frame, region)
    out.parent.mkdir(parents=True, exist_ok=True)
    bbox = f"{w:.6f},{s:.6f},{e:.6f},{n:.6f}"
    print(f"overture buildings: downloading bbox {bbox} ...", flush=True)
    subprocess.run([str(cli), "download", f"--bbox={bbox}", "-f", "geojson", "-t", "building", "-o", str(out)],
                   check=True)
    state = json.loads(Path(str(out) + ".state").read_text(encoding="utf-8")) \
        if Path(str(out) + ".state").exists() else {}
    payload = out.read_bytes()
    meta = {"source": "Overture Maps Foundation, theme=buildings type=building",
            "release": state.get("last_release"), "bbox_wsen": [w, s, e, n],
            "retrieved_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
            "bytes": len(payload), "sha256": hashlib.sha256(payload).hexdigest(),
            "licence": {"name": "ODbL 1.0 (per-feature `sources[].license`)",
                        "url": "https://docs.overturemaps.org/attribution/",
                        "attribution": "(c) OpenStreetMap contributors, Overture Maps Foundation; "
                                       "includes Google Open Buildings and Microsoft ML Buildings"}}
    Path(str(out) + ".source.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
    print(f"overture buildings: {len(json.loads(payload)['features'])} features, release {meta['release']}")


def resolve_places(cfg, frame, refresh):
    cache_dir = DATA / "Raw" / "places"
    results = []
    for city in cfg["cities"]:
        for p in city["places"]:
            rec = {"city": city["id"], "place": p["id"], "kind": p["kind"]}
            tokens = expected_tokens(p)
            h, used_query, rejected = None, None, []
            for qi, query in enumerate([p["query"]] + p.get("alt_queries", [])):
                path = cache_dir / f"{city['id']}__{p['id']}{'' if qi == 0 else '__alt' + str(qi)}.json"
                url = NOMINATIM + urllib.parse.urlencode({"q": query, "format": "jsonv2", "limit": 5,
                                                         "countrycodes": "in", "polygon_geojson": 1})
                if refresh or not path.exists():
                    write_raw(path, http_get(url), url)
                    time.sleep(1.1)       # Nominatim policy: max 1 req/s
                for cand in json.loads(path.read_text(encoding="utf-8")):
                    if name_matches(cand, tokens):
                        h, used_query = cand, query
                        break
                    rejected.append(cand["display_name"].split(",")[0])
                if h:
                    break
            rec["query"] = used_query or p["query"]
            if rejected:
                rec["rejected_candidates"] = sorted(set(rejected))[:6]
            if h:
                lon, lat = float(h["lon"]), float(h["lat"])
                x, y, _ = frame.to_local(lon, lat)
                rec.update(status="resolved", lat=lat, lon=lon,
                           local_m=[round(x, 2), round(y, 2)],
                           unreal_uu=[round(v, 1) for v in frame.local_to_unreal(x, y)[:2]],
                           distance_from_origin_km=round(math.hypot(x, y) / 1000, 2),
                           osm=f"{h['osm_type']}/{h['osm_id']}", osm_class=f"{h['category']}={h['type']}",
                           matched_name=h["display_name"], has_polygon=h["geojson"]["type"] != "Point",
                           needs_review=True)
                if h["geojson"]["type"] in ("Polygon", "MultiPolygon"):
                    rec["boundary_geojson"] = h["geojson"]   # sector boundary, WGS84
            else:
                rec.update(status="not_found", needs_review=True)
            results.append(rec)
            print(f"  {city['id']:10} {p['id']:22} {rec['status']:9} "
                  f"{rec.get('osm_class', ''):28} {rec.get('matched_name', '')[:70]}")
    out = DATA / "places_resolved.json"
    out.write_text(json.dumps({"licence": LICENCE, "origin": frame.describe(), "places": results}, indent=2),
                   encoding="utf-8")
    found = sum(r["status"] == "resolved" for r in results)
    print(f"{found}/{len(results)} places resolved -> {out.relative_to(HERE)} (all flagged needs_review)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--region")
    ap.add_argument("--places", action="store_true")
    ap.add_argument("--refresh", action="store_true")
    args = ap.parse_args()
    if not args.region and not args.places:
        ap.error("give --region <id> and/or --places")
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    frame = WorldFrame.from_config(CONFIG)
    if args.region:
        extract_region(cfg, frame, args.region, args.refresh)
        region = next(r for r in cfg["regions"] if r["id"] == args.region)
        if "overture_buildings" in region.get("sources", []):
            extract_overture(cfg, frame, args.region, args.refresh)
    if args.places:
        resolve_places(cfg, frame, args.refresh)


if __name__ == "__main__":
    main()

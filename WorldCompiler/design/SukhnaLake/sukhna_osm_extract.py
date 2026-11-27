"""Research extract: OpenStreetMap features around Sukhna Lake (read-only analysis input).

  python design/SukhnaLake/sukhna_osm_extract.py

Downloads the OSM API v0.6 map for a bbox around the lake (chunked, cached in data/osm_raw/),
then writes data/sukhna_features.json: every tagged node/way/relation with its tags, WGS84
centroid and, for ways, the projected local-metre geometry in the shared Tricity frame
(UTM 43N, Amity origin, x = East, y = North). Nothing in the game world is changed.
"""
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC = HERE.parents[1]
sys.path.insert(0, str(WC))
import extract_map as em            # reuse the compiler's downloader (same user agent, retries)
from tricity import geo             # noqa: E402

DATA = HERE / "data"
RAW = DATA / "osm_raw"
# lake relation 8421510 spans roughly 76.80-76.84 E, 30.73-30.76 N; take a margin for roads / parking
BBOX = (76.797, 30.728, 76.842, 30.762)       # w, s, e, n


def main():
    RAW.mkdir(parents=True, exist_ok=True)
    cfg = json.loads((WC / "config" / "tricity_regions.json").read_text(encoding="utf-8"))
    frame = geo.WorldFrame.from_config(WC / "config" / "tricity_regions.json")
    o = cfg["world_origin"]
    nodes, ways, rels = {}, {}, {}
    w0, s0, e0, n0 = BBOX
    for _, (w, s, e, n) in em.chunks(w0, s0, e0, n0):
        f = RAW / "osm_{:.4f}_{:.4f}_{:.4f}_{:.4f}.json".format(w, s, e, n)
        if not f.exists():
            url = em.OSM_API.format(w=w, s=s, e=e, n=n)
            payload = em.http_get(url)
            em.write_raw(f, payload, url)
        for el in json.loads(f.read_text(encoding="utf-8"))["elements"]:
            {"node": nodes, "way": ways, "relation": rels}[el["type"]][el["id"]] = el

    def local(lat, lon):
        x, y, _ = frame.to_local(lon, lat)
        return [round(x, 2), round(y, 2)]

    feats = []
    for n_ in nodes.values():
        if n_.get("tags"):
            feats.append({"osm": "node/{}".format(n_["id"]), "tags": n_["tags"], "lat": n_["lat"], "lon": n_["lon"],
                          "local_m": local(n_["lat"], n_["lon"])})
    for w in ways.values():
        if not w.get("tags"):
            continue
        pts = [(nodes[i]["lat"], nodes[i]["lon"]) for i in w["nodes"] if i in nodes]
        if not pts:
            continue
        lat = sum(p[0] for p in pts) / len(pts)
        lon = sum(p[1] for p in pts) / len(pts)
        loc = [local(*p) for p in pts]
        length = sum(math.dist(a, b) for a, b in zip(loc, loc[1:]))
        area = 0.0
        if len(loc) > 3 and w["nodes"][0] == w["nodes"][-1]:
            area = abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(loc, loc[1:]))) / 2
        feats.append({"osm": "way/{}".format(w["id"]), "tags": w["tags"], "lat": round(lat, 7), "lon": round(lon, 7),
                      "local_m": local(lat, lon), "length_m": round(length, 1), "area_m2": round(area, 1),
                      "closed": w["nodes"][0] == w["nodes"][-1], "geometry_local_m": loc,
                      "geometry_wgs84": [[round(p[0], 7), round(p[1], 7)] for p in pts]})
    for r in rels.values():
        if r.get("tags"):
            feats.append({"osm": "relation/{}".format(r["id"]), "tags": r["tags"],
                          "members": [{"type": m["type"], "ref": m["ref"], "role": m.get("role", "")} for m in r["members"]][:200]})
    out = {"bbox_wgs84": BBOX, "origin": o, "frame": "UTM 43N -> local metres from Amity origin (x East, y North)",
           "licence": "OpenStreetMap contributors, ODbL 1.0", "counts": {"nodes": len(nodes), "ways": len(ways), "relations": len(rels)},
           "features": feats}
    (DATA / "sukhna_features.json").write_text(json.dumps(out, ensure_ascii=False), encoding="utf-8")
    print("nodes {} ways {} relations {} tagged features {}".format(len(nodes), len(ways), len(rels), len(feats)))


if __name__ == "__main__":
    main()

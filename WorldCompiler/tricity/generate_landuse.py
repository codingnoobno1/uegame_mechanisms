"""Land use / parks / water / open space polygons (stored once, tiles reference them)."""
from . import geom
from .classify_features import landuse_class


def generate(data, keep):
    out = []
    for wid in sorted(data.ways):
        w = data.ways[wid]
        tags = w.get("tags", {})
        if "building" in tags:
            continue
        cls, src = landuse_class(tags)
        if cls is None:
            continue
        ring, status = data.polygon(w, min_area_m2=10.0)
        if ring is None:
            continue
        # keep if any vertex or the centroid is inside the region
        if not (keep(geom.centroid(ring)) or any(keep(p) for p in ring)):
            continue
        x0, y0, x1, y1 = geom.bbox(ring)
        out.append({"id": f"osm_way_{wid}", "class": cls, "source_tag": src, "name": tags.get("name"),
                    "area_m2": round(geom.signed_area(ring), 1),
                    "bbox": [round(x0, 2), round(y0, 2), round(x1, 2), round(y1, 2)],
                    "ring": [[round(x, 2), round(y, 2)] for x, y in ring], "geometry_status": status})
    rivers = []
    for wid in sorted(data.ways):
        t = data.ways[wid].get("tags", {})
        if t.get("waterway") in ("river", "stream", "canal", "drain", "nala"):
            pts = data.way_points(data.ways[wid])
            if len(pts) >= 2 and any(keep(p) for p in pts):
                rivers.append({"id": f"osm_way_{wid}", "waterway": t["waterway"], "name": t.get("name"),
                               "points": [[round(x, 2), round(y, 2)] for x, y in pts]})
    return out, rivers

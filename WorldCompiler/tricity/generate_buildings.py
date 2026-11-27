"""Deterministic building metadata from OSM footprints.

Missing attributes are filled with seeded estimates and flagged
`estimated: true`, so later art passes can tell real data from guesses.
"""
import hashlib
import math

from . import GENERATOR_VERSION, geom
from .classify_features import building_class

FLOOR_HEIGHT_M = 3.2
# class -> (min levels, max levels) used only when OSM has no height/levels
LEVEL_RANGE = {"minor": (1, 1), "residential": (1, 3), "pg": (3, 5), "commercial": (1, 4), "institutional": (2, 5),
               "industrial": (1, 2), "unknown": (1, 3)}


def stable_seed(feature_id):
    """Same id + generator version -> same seed, on every machine, forever."""
    h = hashlib.sha1(f"{feature_id}|{GENERATOR_VERSION}".encode()).hexdigest()
    return int(h[:8], 16)


def _parse_float(v):
    try:
        return float(str(v).split()[0].replace("m", ""))
    except (ValueError, IndexError):
        return None


def size_class(area_m2):
    """Class guess for footprints with no tags (ML-detected). Always flagged as estimated.
    PGs can't be told apart from houses by footprint alone; they need names/tags."""
    if area_m2 < 30:
        return "minor"           # sheds, kiosks, guard rooms, water-tank rooms
    if area_m2 <= 350:
        return "residential"     # typical Mohali kothi / independent floor plots
    return "unknown"             # large: institutional / commercial / PG block / apartments


def make_building(fid, ring, status, cls, source, overrides, levels=None, height=None,
                  estimated=None, extra=None):
    seed = stable_seed(fid)
    estimated = list(estimated or [])
    if levels is None:
        lo, hi = LEVEL_RANGE[cls]
        levels = lo + seed % (hi - lo + 1)
        estimated.append("levels")
    if height is None:
        height = levels * FLOOR_HEIGHT_M
        estimated.append("height")
    c = geom.centroid(ring)
    cx, cy, length, width, yaw = geom.min_area_rect(ring)
    rec = {
        "id": fid, "class": cls, "source": source,
        "levels": int(levels), "height_m": round(height, 2), "estimated": estimated,
        "footprint": [[round(x, 2), round(y, 2)] for x, y in ring],
        "area_m2": round(geom.signed_area(ring), 1),
        "centroid": [round(c[0], 2), round(c[1], 2)],
        "obb": {"cx": round(cx, 2), "cy": round(cy, 2), "length": round(length, 2),
                "width": round(width, 2), "yaw_deg": round(yaw, 3)},
        "geometry_status": status, "seed": seed, "override": None,
    }
    rec.update(extra or {})
    for pred, info in overrides:
        if pred(fid, c):
            rec["override"] = info
            break
    return rec


def generate(data, keep, overrides):
    """OSM buildings. data: GeoData; keep(point)->bool region filter; overrides: list of (pred, info)."""
    out = []
    for wid in sorted(data.ways):
        w = data.ways[wid]
        tags = w.get("tags", {})
        if "building" not in tags or tags.get("building") == "no":
            continue
        ring, status = data.polygon(w)
        if ring is None or not keep(geom.centroid(ring)):
            continue
        out.append(make_building(
            f"osm_way_{wid}", ring, status, building_class(tags), "OpenStreetMap", overrides,
            levels=_parse_float(tags.get("building:levels")), height=_parse_float(tags.get("height")),
            extra={"osm_building": tags.get("building"), "name": tags.get("name")}))
    return out


def duplicates(buildings, tol_m=0.5):
    """Pairs of buildings whose centroids and areas nearly coincide (double-mapped)."""
    seen, dups = {}, []
    for b in buildings:
        key = (round(b["centroid"][0] / tol_m), round(b["centroid"][1] / tol_m))
        if key in seen and math.isclose(seen[key]["area_m2"], b["area_m2"], rel_tol=0.05):
            dups.append((seen[key]["id"], b["id"]))
        seen.setdefault(key, b)
    return dups

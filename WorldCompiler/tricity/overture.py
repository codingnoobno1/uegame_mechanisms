"""Merge Overture Maps building footprints with the OSM buildings (stdlib only).

Rules
  * OSM wins: it carries names and tags. An Overture feature is dropped when it
    is the same OSM way (Overture keeps `record_id` "w<id>@<ver>"), or when it
    overlaps an OSM building (centroid of one inside the other).
  * Overture ids (GERS) are stable across releases -> `ovt_<id>` + seed.
  * Untagged ML footprints get a size-based class guess, flagged in `estimated`.
"""
import json
import re
from pathlib import Path

from . import geom
from .generate_buildings import _parse_float, make_building, size_class

_WAY = re.compile(r"^w(\d+)")


def load(path, frame):
    doc = json.loads(Path(path).read_text(encoding="utf-8"))
    if doc.get("type") != "FeatureCollection":
        raise ValueError(f"not a GeoJSON FeatureCollection: {path}")
    return doc["features"]


def _primary_source(props):
    srcs = props.get("sources") or []
    s = srcs[0] if srcs else {}
    return s.get("dataset") or "unknown", s.get("record_id"), s.get("confidence"), s.get("license")


def merge(features, frame, keep, overrides, osm_buildings):
    """Returns (added_buildings, report)."""
    osm_ids = {b["id"] for b in osm_buildings}
    osm_rings = [(b["id"], [tuple(p) for p in b["footprint"]], tuple(b["centroid"])) for b in osm_buildings]
    report = {"overture_features": len(features), "added": 0, "skipped_same_osm_way": 0,
              "skipped_overlaps_osm": 0, "skipped_outside_region": 0, "skipped_invalid": 0,
              "repaired": 0, "by_source": {}}
    out = []
    for f in sorted(features, key=lambda f: str(f.get("id") or f["properties"].get("id"))):
        props = f.get("properties", {})
        gid = str(f.get("id") or props.get("id"))
        g = f.get("geometry") or {}
        if g.get("type") == "Polygon":
            outer = g["coordinates"][0]
        elif g.get("type") == "MultiPolygon":     # take the largest part's outer ring
            outer = max((p[0] for p in g["coordinates"]), key=len)
        else:
            report["skipped_invalid"] += 1
            continue
        if props.get("is_underground"):
            continue
        dataset, record_id, confidence, licence = _primary_source(props)

        m = _WAY.match(str(record_id or ""))
        if dataset == "OpenStreetMap" and m and f"osm_way_{m.group(1)}" in osm_ids:
            report["skipped_same_osm_way"] += 1
            continue

        ring = geom.clean_ring([frame.to_local(lon, lat)[:2] for lon, lat in outer])
        if len(ring) < 3 or abs(geom.signed_area(ring)) < 4.0:
            report["skipped_invalid"] += 1
            continue
        status = "ok"
        if not geom.is_simple(ring):
            ring, status = geom.convex_hull(ring), "repaired_convex_hull"
            report["repaired"] += 1
        if geom.signed_area(ring) < 0:
            ring = ring[::-1]
        c = geom.centroid(ring)
        if not keep(c):
            report["skipped_outside_region"] += 1
            continue
        if any(geom.point_in_ring(c, r) or geom.point_in_ring(oc, ring) for _, r, oc in osm_rings):
            report["skipped_overlaps_osm"] += 1
            continue

        cls_tag = props.get("class") or props.get("subtype")
        area = abs(geom.signed_area(ring))
        if cls_tag in ("house", "residential", "apartments", "detached"):
            cls, est = "residential", []
        elif cls_tag in ("commercial", "office", "retail"):
            cls, est = "commercial", []
        else:
            cls, est = size_class(area), ["class"]
        levels = _parse_float(props.get("num_floors"))
        height = _parse_float(props.get("height"))
        names = props.get("names") or {}
        out.append(make_building(
            f"ovt_{gid}", ring, status, cls, dataset, overrides, levels=levels, height=height, estimated=est,
            extra={"name": names.get("primary") if isinstance(names, dict) else None,
                   "overture_id": gid, "confidence": confidence, "source_licence": licence}))
        report["added"] += 1
        report["by_source"][dataset] = report["by_source"].get(dataset, 0) + 1
    return out, report

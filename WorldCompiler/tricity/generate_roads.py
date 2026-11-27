"""One continuous road graph for the whole region.

Roads are stored ONCE, globally, with shared OSM-derived ids. Tiles only hold
references to segments (assigned by segment midpoint), so a road crossing a
tile edge is never cut (no gaps) and never stored twice (no overlaps).
"""
import math
from collections import defaultdict

from .classify_features import ROAD_DEFAULTS, road_kind


def _lanes(tags, default):
    try:
        return max(1, int(str(tags.get("lanes", "")).split(";")[0]))
    except ValueError:
        return default


def generate(data, keep, driving_side="left"):
    roads, segments = [], []
    node_use = defaultdict(set)          # node id -> set of road ids touching it
    for wid in sorted(data.ways):
        w = data.ways[wid]
        tags = w.get("tags", {})
        kind = road_kind(tags)
        if kind is None:
            continue
        nds = [n for n in w.get("nodes", []) if n in data.nodes]
        if len(nds) < 2:
            continue
        pts = [data.nodes[n] for n in nds]
        if not any(keep(p) for p in pts):
            continue
        hw = tags["highway"]
        lanes_default, width_default = ROAD_DEFAULTS.get(hw, (1, 2.0))
        lanes = _lanes(tags, lanes_default) if kind == "road" else 0
        width = width_default if kind == "road" else (2.0 if hw != "steps" else 1.5)
        try:
            width = float(str(tags.get("width", width)).split()[0])
        except ValueError:
            pass
        rid = f"osm_way_{wid}"
        roads.append({
            "id": rid, "kind": kind, "highway": hw, "name": tags.get("name"), "ref": tags.get("ref"),
            "lanes": lanes, "width_m": round(width, 2),
            "oneway": tags.get("oneway") in ("yes", "1", "true") or tags.get("junction") == "roundabout",
            "roundabout": tags.get("junction") == "roundabout",
            "bridge": tags.get("bridge") not in (None, "no"), "layer": int(tags.get("layer", 0) or 0),
            "driving_side": driving_side, "status": "construction" if hw == "construction" else "open",
            "nodes": nds, "points": [[round(x, 2), round(y, 2)] for x, y in pts],
            "estimated": [k for k in ("lanes", "width") if k not in tags],
        })
        for n in nds:
            node_use[n].add(rid)
        for i in range(len(nds) - 1):
            a, b = pts[i], pts[i + 1]
            length = math.hypot(b[0] - a[0], b[1] - a[1])
            if length < 0.05:
                continue
            mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            if not keep(mid):
                continue
            segments.append({"id": f"{rid}:{i}", "road": rid, "a": nds[i], "b": nds[i + 1],
                             "mid": [round(mid[0], 2), round(mid[1], 2)], "length_m": round(length, 2),
                             "yaw_deg": round(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 3)})

    # intersections: a node shared by 2+ roads, or an interior node used twice
    intersections = []
    for n in sorted(node_use):
        if len(node_use[n]) >= 2 and keep(data.nodes[n]):
            x, y = data.nodes[n]
            intersections.append({"node": n, "at": [x, y], "roads": sorted(node_use[n]),
                                  "degree": len(node_use[n])})
    return roads, segments, intersections


def connected_components(segments):
    parent = {}

    def find(a):
        parent.setdefault(a, a)
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    for s in segments:
        ra, rb = find(s["a"]), find(s["b"])
        if ra != rb:
            parent[ra] = rb
    groups = defaultdict(int)
    for s in segments:
        groups[find(s["a"])] += 1
    return sorted(groups.values(), reverse=True)

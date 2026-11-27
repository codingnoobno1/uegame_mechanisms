"""Load raw OSM, project every node once, validate and repair polygons."""
import hashlib
import json
from pathlib import Path

from . import geom


class GeoData:
    def __init__(self, path, frame):
        raw = Path(path).read_bytes()
        try:
            doc = json.loads(raw.decode("utf-8"))
            elements = doc["elements"]
        except (ValueError, KeyError) as exc:
            raise ValueError(f"corrupted dataset {path}: {exc}")
        self.source_sha256 = hashlib.sha256(raw).hexdigest()
        self.licence = doc.get("licence")
        self.nodes = {}
        self.ways = {}
        self.relations = {}
        self.report = {"missing_node_refs": 0, "ways_incomplete": 0, "polygons_repaired": 0,
                       "polygons_dropped": 0, "nodes": 0, "ways": 0}
        for e in elements:
            if e["type"] == "node" and "lat" in e:
                x, y, _ = frame.to_local(e["lon"], e["lat"])
                self.nodes[e["id"]] = (round(x, 3), round(y, 3))
            elif e["type"] == "way":
                self.ways[e["id"]] = e
            elif e["type"] == "relation":
                self.relations[e["id"]] = e
        self.report["nodes"], self.report["ways"] = len(self.nodes), len(self.ways)
        for w in self.ways.values():
            missing = sum(1 for n in w.get("nodes", []) if n not in self.nodes)
            if missing:
                self.report["missing_node_refs"] += missing
                self.report["ways_incomplete"] += 1

    def way_points(self, way):
        return [self.nodes[n] for n in way.get("nodes", []) if n in self.nodes]

    def polygon(self, way, min_area_m2=1.0):
        """Valid CCW ring for a closed way, or None. Self-intersecting rings are
        repaired to their convex hull and flagged."""
        nd = way.get("nodes", [])
        if len(nd) < 4 or nd[0] != nd[-1] or any(n not in self.nodes for n in nd):
            return None, None
        ring = geom.clean_ring([self.nodes[n] for n in nd])
        if len(ring) < 3:
            self.report["polygons_dropped"] += 1
            return None, None
        status = "ok"
        if not geom.is_simple(ring):
            ring = geom.convex_hull(ring)
            status = "repaired_convex_hull"
            self.report["polygons_repaired"] += 1
        a = geom.signed_area(ring)
        if abs(a) < min_area_m2:
            self.report["polygons_dropped"] += 1
            return None, None
        if a < 0:
            ring = ring[::-1]
        return ring, status

    def _stitch_rings(self, way_ids):
        """Stitch ordered/unordered OSM way node chains into closed coordinate rings."""
        chains = []
        for wid in way_ids:
            w = self.ways.get(wid)
            if not w:
                continue
            nds = [n for n in w.get("nodes", []) if n in self.nodes]
            if len(nds) >= 2:
                chains.append(nds)
        closed = []
        while chains:
            cur = list(chains.pop(0))
            changed = True
            while changed and cur[0] != cur[-1]:
                changed = False
                for idx, ch in enumerate(chains):
                    if ch[0] == cur[-1]:
                        cur.extend(ch[1:])
                        chains.pop(idx)
                        changed = True
                        break
                    if ch[-1] == cur[-1]:
                        cur.extend(reversed(ch[:-1]))
                        chains.pop(idx)
                        changed = True
                        break
                    if ch[-1] == cur[0]:
                        cur = list(ch[:-1]) + cur
                        chains.pop(idx)
                        changed = True
                        break
                    if ch[0] == cur[0]:
                        cur = list(reversed(ch[1:])) + cur
                        chains.pop(idx)
                        changed = True
                        break
            if len(cur) >= 4 and cur[0] == cur[-1]:
                closed.append([self.nodes[n] for n in cur])
        return closed

    def multipolygon(self, rel, min_area_m2=10.0):
        """Assemble an OSM multipolygon relation into (outer_rings_ccw, inner_rings_cw).
        Returns ([], []) if no valid outer ring can be formed."""
        members = rel.get("members", [])
        outer_ids = [m["ref"] for m in members if m.get("type") == "way" and m.get("role") in ("outer", "")]
        inner_ids = [m["ref"] for m in members if m.get("type") == "way" and m.get("role") == "inner"]
        outers, inners = [], []
        for raw_ring in self._stitch_rings(outer_ids):
            ring = geom.clean_ring(raw_ring)
            if len(ring) < 3:
                continue
            a = geom.signed_area(ring)
            if abs(a) < min_area_m2:
                continue
            if a < 0:
                ring = ring[::-1]
            outers.append(ring)
        for raw_ring in self._stitch_rings(inner_ids):
            ring = geom.clean_ring(raw_ring)
            if len(ring) < 3:
                continue
            a = geom.signed_area(ring)
            if abs(a) < min_area_m2:
                continue
            if a > 0:
                ring = ring[::-1]
            inners.append(ring)
        return outers, inners

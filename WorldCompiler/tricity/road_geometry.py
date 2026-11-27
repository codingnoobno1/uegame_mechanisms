"""Roads v2: spline-smoothed carriageways, junction patches, kerbs, pavements,
left-hand-traffic lane markings and a lane graph. Pure Python, deterministic.

Pipeline
  1. Split every OSM road way into graph EDGES at junction nodes (degree >= 3).
  2. Smooth each edge with a centripetal Catmull-Rom spline that passes exactly
     through the surveyed OSM nodes (geographic alignment is preserved).
  3. Trim edges back from each junction; fill the junction with one patch
     polygon (so carriageways never overlap -> no Z-fighting).
  4. Offset the spline into carriageway, kerb, pavement and marking ribbons.
  5. Cut triangles into 128 m tiles by triangle centroid. Neighbouring tiles
     share the exact same edge vertices -> no gaps, no duplicates.
  6. Build lanes (left-hand traffic: forward lanes on the LEFT of the way
     direction) with stable ids and junction connections for future traffic.

Coordinates are local metres (x East, y North, z Up). Triangles are emitted
counter-clockwise seen from above in this frame.
"""
import math
from collections import defaultdict

from .geo import tile_id, tile_index

# vertical layering (metres above the ground slab top at z = 0)
Z = {"footpath": 0.02, "asphalt": 0.03, "marking": 0.05, "pavement": 0.15, "kerb": 0.18}
SPLINE_STEP_M = 3.0               # max spacing of spline samples on curves
ARTERIAL = {"trunk", "primary", "secondary", "tertiary"}
KERBED = ARTERIAL                  # slip roads (*_link) stay kerb-free: short, sharply curved
EDGE_LINES = ARTERIAL | {"trunk_link", "primary_link", "secondary_link", "tertiary_link"}
STOP_LINES = ARTERIAL
KERB_MIN_EDGE_M = 12.0            # no kerbs on stubs shorter than this
KERB_JUNCTION_SETBACK_M = 4.0     # kerbs/pavements stop this far before the junction patch
CENTRE_MARKED = KERBED | {"residential", "unclassified", "living_street"}
KERB_W, PAVE_W = 0.25, 1.8
LINE_W, STOP_W = 0.12, 0.30
DASH, GAP = 3.0, 4.5              # broken centre line rhythm (urban)
SPEED_KPH = {"primary": 50, "secondary": 40, "tertiary": 40, "residential": 25, "service": 15,
             "unclassified": 30, "living_street": 15}


# ------------------------------------------------------------------ vectors
def _sub(a, b): return (a[0] - b[0], a[1] - b[1])
def _add(a, b): return (a[0] + b[0], a[1] + b[1])
def _mul(a, s): return (a[0] * s, a[1] * s)
def _len(a): return math.hypot(a[0], a[1])
def _left(d): return (-d[1], d[0])


def _norm(a):
    n = _len(a)
    return (a[0] / n, a[1] / n) if n > 1e-9 else (0.0, 0.0)


# ------------------------------------------------------------------ splines
def catmull_rom(points, step=SPLINE_STEP_M, closed=False, max_straight_step=None):
    """Centripetal Catmull-Rom through every input point (alpha = 0.5).
    Straight runs stay straight unless `max_straight_step` is provided (used by
    3D terrain-following road compilation so long straight spans track elevation)."""
    pts = [tuple(p) for p in points]
    n = len(pts)
    if n < 2:
        return pts
    if n == 2:
        if max_straight_step is None or max_straight_step <= 0:
            return pts
        p1, p2 = pts[0], pts[1]
        seg = _len(_sub(p2, p1))
        k = max(1, int(math.ceil(seg / max_straight_step)))
        return [(p1[0] + (p2[0] - p1[0]) * s / k, p1[1] + (p2[1] - p1[1]) * s / k) for s in range(k + 1)]
    out = []
    for i in range(n - 1):
        p1, p2 = pts[i], pts[i + 1]
        p0 = pts[i - 1] if i > 0 else (pts[-2] if closed else _sub(_mul(p1, 2), p2))
        p3 = pts[i + 2] if i + 2 < n else (pts[1] if closed else _sub(_mul(p2, 2), p1))
        out.append(p1)
        seg = _len(_sub(p2, p1))
        # straight span (both neighbours collinear) -> no bend subdivision needed
        d0, d1, d2 = _norm(_sub(p1, p0)), _norm(_sub(p2, p1)), _norm(_sub(p3, p2))
        bend = max(abs(d0[0] * d1[1] - d0[1] * d1[0]), abs(d1[0] * d2[1] - d1[1] * d2[0]))
        if bend > 0.02:
            eff_step = min(step, max_straight_step) if max_straight_step else step
            k = int(math.ceil(seg / eff_step))
        elif max_straight_step is not None and max_straight_step > 0 and seg > max_straight_step:
            k = int(math.ceil(seg / max_straight_step))
            for s in range(1, k):
                w = s / k
                out.append((p1[0] + (p2[0] - p1[0]) * w, p1[1] + (p2[1] - p1[1]) * w))
            continue
        else:
            k = 1
        if k <= 1:
            continue

        def tj(ti, a, b):
            return ti + max(_len(_sub(b, a)), 1e-6) ** 0.5
        t0 = 0.0
        t1 = tj(t0, p0, p1)
        t2 = tj(t1, p1, p2)
        t3 = tj(t2, p2, p3)
        for s in range(1, k):
            t = t1 + (t2 - t1) * s / k

            def lerp(a, b, ta, tb):
                w = (t - ta) / (tb - ta)
                return (a[0] * (1 - w) + b[0] * w, a[1] * (1 - w) + b[1] * w)
            a1, a2, a3 = lerp(p0, p1, t0, t1), lerp(p1, p2, t1, t2), lerp(p2, p3, t2, t3)
            b1, b2 = lerp(a1, a2, t0, t2), lerp(a2, a3, t1, t3)
            out.append(lerp(b1, b2, t1, t2))
    out.append(pts[-1])
    return out


def cumulative(pts):
    c = [0.0]
    for a, b in zip(pts, pts[1:]):
        c.append(c[-1] + _len(_sub(b, a)))
    return c


def slice_polyline(pts, s0, s1, cum=None):
    """Sub-polyline between arc lengths s0 < s1."""
    cum = cum or cumulative(pts)
    s0, s1 = max(0.0, s0), min(cum[-1], s1)
    if s1 - s0 < 1e-6:
        return []

    def at(s):
        for i in range(len(cum) - 1):
            if cum[i + 1] >= s:
                w = (s - cum[i]) / max(cum[i + 1] - cum[i], 1e-9)
                return i, (pts[i][0] + (pts[i + 1][0] - pts[i][0]) * w, pts[i][1] + (pts[i + 1][1] - pts[i][1]) * w)
        return len(pts) - 2, pts[-1]
    i0, a = at(s0)
    i1, b = at(s1)
    return [a] + [pts[j] for j in range(i0 + 1, i1 + 1)] + [b]


def offset_polyline(pts, off):
    """Parallel curve; +off = left of travel direction. Mitred joints, clamped."""
    n = len(pts)
    out = []
    for i in range(n):
        if i == 0:
            nl = _left(_norm(_sub(pts[1], pts[0])))
            out.append(_add(pts[0], _mul(nl, off)))
        elif i == n - 1:
            nl = _left(_norm(_sub(pts[-1], pts[-2])))
            out.append(_add(pts[-1], _mul(nl, off)))
        else:
            l1 = _left(_norm(_sub(pts[i], pts[i - 1])))
            l2 = _left(_norm(_sub(pts[i + 1], pts[i])))
            bis = _norm(_add(l1, l2))
            if bis == (0.0, 0.0):
                bis = l1
            cos = bis[0] * l1[0] + bis[1] * l1[1]
            out.append(_add(pts[i], _mul(bis, off / max(cos, 0.5))))
    return out


# ------------------------------------------------------------------ mesh bins
class TileMeshes:
    """Triangles binned into tiles by centroid; one bin per (tile, layer)."""

    def __init__(self, tile_size, keep=None):
        self.tile_size = tile_size
        self.keep = keep or (lambda p: True)     # region clip: triangles outside are dropped
        self.bins = defaultdict(lambda: {"v": [], "t": []})
        self.area = defaultdict(float)

    def tri(self, layer, a, b, c, z):
        area = ((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2
        if abs(area) < 1e-6:
            return
        if area < 0:
            b, c = c, b
        cx, cy = (a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3
        if not self.keep((cx, cy)):
            return
        key = (tile_index(cx, cy, self.tile_size), layer)
        binr = self.bins[key]
        base = len(binr["v"])
        for p in (a, b, c):
            binr["v"].append((p[0], p[1], p[2] if len(p) > 2 else z))
        binr["t"].append((base, base + 1, base + 2))
        self.area[layer] += abs(area)

    def wall(self, layer, a, b, z0, z1):
        """Vertical quad from a->b between z0 and z1 (kerb face)."""
        if not self.keep(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)):
            return
        quad = [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)]
        for tri in ((quad[0], quad[1], quad[2]), (quad[0], quad[2], quad[3])):
            # same rule as flat triangles: the tile holding the triangle's (x, y) centroid
            cx, cy = sum(p[0] for p in tri) / 3, sum(p[1] for p in tri) / 3
            binr = self.bins[(tile_index(cx, cy, self.tile_size), layer)]
            base = len(binr["v"])
            binr["v"] += list(tri)
            binr["t"].append((base, base + 1, base + 2))

    def strip(self, layer, left, right, z):
        for i in range(len(left) - 1):
            self.tri(layer, right[i], right[i + 1], left[i + 1], z)
            self.tri(layer, right[i], left[i + 1], left[i], z)

    def ribbon(self, layer, pts, off_lo, off_hi, z):
        if len(pts) >= 2:
            self.strip(layer, offset_polyline(pts, off_hi), offset_polyline(pts, off_lo), z)

    def export(self, origin_of_tile):
        """{tile_id: {layer: {"origin": [x,y], "v": [...], "t": [...]}}} with tile-relative coords."""
        out = defaultdict(dict)
        for ((ix, iy), layer) in sorted(self.bins):
            b = self.bins[((ix, iy), layer)]
            ox, oy = origin_of_tile(ix, iy)
            out[tile_id(ix, iy)][layer] = {
                "origin": [ox, oy],
                "v": [[round(x - ox, 3), round(y - oy, 3), round(z, 3)] for x, y, z in b["v"]],
                "t": [list(t) for t in b["t"]],
            }
        return dict(out)


# ------------------------------------------------------------------ graph
def build_edges(roads):
    """Split ways at junction nodes. Returns edges + node degree map."""
    drive = [r for r in roads if r["kind"] == "road"]
    deg = defaultdict(int)
    for r in drive:
        nds = r["nodes"]
        for i, n in enumerate(nds):
            deg[n] += 1 if i in (0, len(nds) - 1) else 2
    edges = []
    for r in drive:
        nds, pts = r["nodes"], [tuple(p) for p in r["points"]]
        cut = [0] + [i for i in range(1, len(nds) - 1) if deg[nds[i]] >= 3] + [len(nds) - 1]
        for a, b in zip(cut, cut[1:]):
            if b - a < 1:
                continue
            edges.append({"id": "{}:{}-{}".format(r["id"], nds[a], nds[b]), "road": r, "nodes": nds[a:b + 1],
                          "raw": pts[a:b + 1], "start": nds[a], "end": nds[b],
                          "closed": nds[a] == nds[b]})
    return edges, deg


def _lane_layout(road):
    """Return (lanes_fwd, lanes_bwd, lane_width, centre_offset). Left-hand traffic:
    forward lanes occupy the LEFT half, i.e. offsets in [centre, +half_width]."""
    w = road["width_m"]
    hw = w / 2
    if road["oneway"]:
        nf, nb = max(1, road["lanes"]), 0
    else:
        nf = max(1, road["lanes"] // 2)
        nb = max(1, road["lanes"] - nf)
    lw = w / (nf + nb)
    centre = hw - nf * lw            # boundary between backward (right) and forward (left) lanes
    return nf, nb, lw, centre


def build(roads, tile_size, keep):
    """Returns (tile_meshes_export, lanes, connections, stats)."""
    edges, deg = build_edges(roads)
    meshes = TileMeshes(tile_size, keep)

    # junction radius from the widest incident road
    inc = defaultdict(list)
    for e in edges:
        if deg[e["start"]] >= 3:
            inc[e["start"]].append((e, "start"))
        if deg[e["end"]] >= 3:
            inc[e["end"]].append((e, "end"))
    radius = {n: max(e["road"]["width_m"] for e, _ in lst) / 2 + 1.0 for n, lst in inc.items()}
    on_roundabout = {n for n, lst in inc.items() if any(e["road"]["roundabout"] for e, _ in lst)}

    corners = defaultdict(list)     # junction node -> trimmed carriageway corner points
    node_pos = {}
    lanes, stats = [], defaultdict(int)
    for e in edges:
        r = e["road"]
        pts = catmull_rom(e["raw"], closed=e["closed"])
        node_pos[e["start"]], node_pos[e["end"]] = e["raw"][0], e["raw"][-1]
        cum = cumulative(pts)
        length = cum[-1]
        t0 = radius.get(e["start"], 0.0)
        t1 = radius.get(e["end"], 0.0)
        if t0 + t1 > 0.9 * length:                    # very short edge between two junctions
            scale = 0.9 * length / max(t0 + t1, 1e-9)
            t0, t1 = t0 * scale, t1 * scale
        pts = slice_polyline(pts, t0, length - t1, cum)
        if len(pts) < 2 or not any(keep(p) for p in pts):
            continue
        e["pts"] = pts
        cum = cumulative(pts)
        hw = r["width_m"] / 2
        hwy = r["highway"]
        stats["edges"] += 1
        stats["spline_samples"] += len(pts)

        # carriageway
        meshes.ribbon("asphalt", pts, -hw, hw, Z["asphalt"])
        if t0 > 0:
            corners[e["start"]] += offset_polyline(pts[:2], hw)[:1] + offset_polyline(pts[:2], -hw)[:1]
        if t1 > 0:
            corners[e["end"]] += offset_polyline(pts[-2:], hw)[-1:] + offset_polyline(pts[-2:], -hw)[-1:]

        # kerbs + pavements on arterial roads, set back from junctions so a raised
        # kerb never sits on another road's carriageway at oblique junctions
        k0 = KERB_JUNCTION_SETBACK_M if t0 > 0 else 0.0
        k1 = KERB_JUNCTION_SETBACK_M if t1 > 0 else 0.0
        kpts = slice_polyline(pts, k0, cum[-1] - k1, cum) if cum[-1] - k0 - k1 > 1.0 else []
        if hwy in KERBED and cum[-1] >= KERB_MIN_EDGE_M and len(kpts) >= 2:
            for side in (1, -1):
                inner, outer = hw, hw + KERB_W
                kerb_in = offset_polyline(kpts, side * inner)
                kerb_out = offset_polyline(kpts, side * outer)
                if side > 0:
                    meshes.strip("kerb", kerb_out, kerb_in, Z["kerb"])
                else:
                    meshes.strip("kerb", kerb_in, kerb_out, Z["kerb"])
                for a, b in zip(kerb_in, kerb_in[1:]):
                    meshes.wall("kerb", a, b, Z["asphalt"], Z["kerb"])
                lo, hi = sorted((side * outer, side * (outer + PAVE_W)))
                meshes.ribbon("pavement", kpts, lo, hi, Z["pavement"])
            stats["kerbed_edges"] += 1

        # markings
        nf, nb, lw, centre = _lane_layout(r)
        zM = Z["marking"]
        if hwy in EDGE_LINES:
            for off in (hw - 0.3, -(hw - 0.3)):
                meshes.ribbon("marking", pts, off - LINE_W / 2, off + LINE_W / 2, zM)
            stats["edge_lines"] += 2
        if not r["roundabout"] and hwy in CENTRE_MARKED:
            divider_offsets = []
            if nb:                                            # two-way: centre line
                solid = (nf + nb) >= 4
                divider_offsets.append((centre, solid))
            divider_offsets += [(centre + k * lw, False) for k in range(1, nf)]
            divider_offsets += [(centre - k * lw, False) for k in range(1, nb)]
            for off, solid in divider_offsets:
                if solid:
                    meshes.ribbon("marking", pts, off - LINE_W / 2, off + LINE_W / 2, zM)
                else:
                    s = 1.0
                    while s < cum[-1] - 1.0:
                        piece = slice_polyline(pts, s, min(s + DASH, cum[-1] - 1.0), cum)
                        if len(piece) >= 2:
                            meshes.ribbon("marking", piece, off - LINE_W / 2, off + LINE_W / 2, zM)
                        s += DASH + GAP
                stats["lane_lines"] += 1
        if hwy in STOP_LINES and not r["roundabout"]:
            # stop / give-way line on the INBOUND half only (left-hand traffic):
            # forward lanes arrive at the end node, backward lanes at the start node.
            # Approaches to a roundabout get a dashed give-way line instead of a stop line.
            for at_end, has, lo, hi in ((True, t1 > 0, centre, hw - 0.3),
                                        (False, t0 > 0 and nb, -(hw - 0.3), centre)):
                if not has:
                    continue
                node = e["end"] if at_end else e["start"]
                s0 = cum[-1] - 1.0 - STOP_W if at_end else 1.0
                piece = slice_polyline(pts, s0, s0 + STOP_W, cum)
                if len(piece) < 2:
                    continue
                if node in on_roundabout:
                    x = lo
                    while x < hi - 0.1:
                        meshes.ribbon("marking", piece, x, min(x + 0.6, hi), zM + 0.002)
                        x += 1.2
                    stats["give_way_lines"] += 1
                else:
                    meshes.ribbon("marking", piece, lo, hi, zM + 0.002)
                    stats["stop_lines"] += 1

        # lanes (kerb-side lane = index 0)
        speed = SPEED_KPH.get(hwy.replace("_link", ""), 30)
        for i in range(nf):
            off = hw - (i + 0.5) * lw
            lp = offset_polyline(pts, off)
            lanes.append(_lane(e, "f", i, lp, lw, speed, e["start"], e["end"]))
        for i in range(nb):
            off = -(hw - (i + 0.5) * lw)
            lp = list(reversed(offset_polyline(pts, off)))
            lanes.append(_lane(e, "b", i, lp, lw, speed, e["end"], e["start"]))

    # junction patches (fan from the junction node over the sorted corners)
    for n, pts in corners.items():
        if n not in node_pos or len(pts) < 3 or not keep(node_pos[n]):
            continue
        c = node_pos[n]
        ring = sorted(pts, key=lambda p: math.atan2(p[1] - c[1], p[0] - c[0]))
        for a, b in zip(ring, ring[1:] + ring[:1]):
            meshes.tri("asphalt", c, a, b, Z["asphalt"])
        stats["junctions"] += 1

    # footpaths (no trimming; they sit just below the carriageway where they cross)
    for r in roads:
        if r["kind"] != "footpath" or len(r["points"]) < 2:
            continue
        if not any(keep(p) for p in r["points"]):
            continue
        meshes.ribbon("footpath", catmull_rom(r["points"]), -r["width_m"] / 2, r["width_m"] / 2, Z["footpath"])
        stats["footpaths"] += 1

    connections = connect_lanes(lanes, deg)
    half = tile_size / 2.0
    export = meshes.export(lambda ix, iy: (ix * tile_size + half, iy * tile_size + half))
    stats = dict(stats)
    stats.update({"lanes": len(lanes), "connections": len(connections),
                  "area_m2": {k: round(v, 1) for k, v in sorted(meshes.area.items())},
                  "tiles_with_road_mesh": len(export)})
    return export, lanes, connections, stats


def _lane(edge, d, i, pts, width, speed, frm, to):
    return {"id": "{}:{}{}".format(edge["id"], d, i), "edge": edge["id"], "road": edge["road"]["id"],
            "dir": d, "index": i, "width_m": round(width, 2), "speed_kph": speed,
            "from_node": frm, "to_node": to, "length_m": round(cumulative(pts)[-1], 2),
            "points": [[round(x, 2), round(y, 2)] for x, y in pts]}


def connect_lanes(lanes, deg):
    """Lane -> lane links at every shared node (no U-turns). Left-hand traffic:
    left turns only from the kerb-side lane (index 0), right turns only from the
    outermost lane, straight from any lane."""
    out_by_node = defaultdict(list)
    for l in lanes:
        out_by_node[l["from_node"]].append(l)
    max_idx = defaultdict(int)
    for l in lanes:
        key = (l["edge"], l["dir"])
        max_idx[key] = max(max_idx[key], l["index"])
    conns = []
    for l in lanes:
        a, b = l["points"][-2], l["points"][-1]
        din = _norm(_sub(b, a))
        cands = []
        for o in out_by_node.get(l["to_node"], []):
            if o["edge"] == l["edge"]:
                continue                                   # no U-turn onto the same edge
            dout = _norm(_sub(o["points"][1], o["points"][0]))
            ang = math.degrees(math.atan2(din[0] * dout[1] - din[1] * dout[0], din[0] * dout[0] + din[1] * dout[1]))
            turn = "left" if ang > 30 else ("right" if ang < -30 else "straight")
            cands.append({"from": l["id"], "to": o["id"], "node": l["to_node"], "turn": turn,
                          "angle_deg": round(ang, 1)})
        # lane discipline: left turns from the kerb lane, right turns from the outer lane.
        # If that would strand the lane (its only exits are banned), allow them instead.
        allowed = [c for c in cands
                   if not (c["turn"] == "left" and l["index"] != 0)
                   and not (c["turn"] == "right" and l["index"] != max_idx[(l["edge"], l["dir"])])]
        conns += allowed if allowed else cands
    conns.sort(key=lambda c: (c["from"], c["to"]))
    return conns


def carriageway_conflicts(buildings, roads):
    """Buildings whose footprint centroid lies on a carriageway (data misalignment)."""
    cell = 40.0
    grid = defaultdict(list)
    for r in roads:
        if r["kind"] != "road":
            continue
        for a, b in zip(r["points"], r["points"][1:]):
            for gx in range(int(min(a[0], b[0]) // cell) - 1, int(max(a[0], b[0]) // cell) + 2):
                for gy in range(int(min(a[1], b[1]) // cell) - 1, int(max(a[1], b[1]) // cell) + 2):
                    grid[(gx, gy)].append((a, b, r["width_m"] / 2, r["id"]))
    hits = {}
    for bld in buildings:
        p = bld["centroid"]
        for a, b, hw, rid in grid.get((int(p[0] // cell), int(p[1] // cell)), []):
            ab = _sub(b, a)
            L2 = ab[0] ** 2 + ab[1] ** 2
            t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1]) / L2))
            q = (a[0] + ab[0] * t, a[1] + ab[1] * t)
            if _len(_sub(p, q)) < hw:
                hits[bld["id"]] = rid
                break
    return hits

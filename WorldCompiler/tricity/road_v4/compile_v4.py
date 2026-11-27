"""Road Factory V4 compiler (M3.6).
    python -I -m tricity.road_v4.compile_v4 <segment_id> [--out WorldData/Compiled_v4_highway] [--override key=value ...]
Segments are defined in registry/segments_m36.json (geography only: OSM road name + window, or synthetic lab lines).
Writes <out>/<segment_id>/: manifest.json, chunks/*.json (visual by material, collision, markings), lanes.json,
roadside.json, interfaces.json, footprint.json. Deterministic: same inputs -> byte-identical outputs.
"""
import argparse
import copy
import glob
import hashlib
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC = HERE.parents[1]
if str(WC) not in sys.path:
    sys.path.insert(0, str(WC))

from tricity.geo import WorldFrame  # noqa: E402
from tricity.road_v4 import FACTORY_VERSION, REGISTRY  # noqa: E402
from tricity.road_v4.frames import RoadLine, cumulative, dedupe, point_at, smooth_polyline  # noqa: E402
from tricity.road_v4.section import build_section, load_markings, load_profiles  # noqa: E402
from tricity.road_v4.sweep import Carriageway, MeshBuf, dash_intervals, marking_ribbons, median_fill, sweep_carriageway  # noqa: E402

OSM = WC / "WorldData/Raw/corridor_amity_sukhna/osm_corridor_arterials_landuse.json"
V3_COL = WC / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna/collision_chunks"
TERRAIN = WC / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna/terrain"


# ------------------------------------------------------------------ geography: OSM one-way pairs
class OsmRoads:
    def __init__(self):
        d = json.loads(OSM.read_text(encoding="utf-8-sig"))
        self.wf = WorldFrame.from_config(WC / "config/tricity_regions.json")
        self.nodes = {e["id"]: self.wf.to_local(e["lon"], e["lat"])[:2] for e in d["elements"] if e["type"] == "node"}
        self.ways = {e["id"]: e for e in d["elements"] if e["type"] == "way" and "highway" in e.get("tags", {})}
        self.node_ways = {}
        for w in self.ways.values():
            for n in w["nodes"]:
                self.node_ways.setdefault(n, set()).add(w["id"])

    def chains(self, name, aliases=()):
        """directed chains of one-way ways with this name (joined end->start). `aliases` (M3.7, optional): further OSM names
        treated as the same road (e.g. the OSM spelling variant "Parv Marg" of Purv Marg near Tribune Chowk)."""
        names = {name, *aliases}
        ws = [w for w in self.ways.values() if w["tags"].get("name") in names and w["tags"].get("oneway") == "yes"]
        by_start = {}
        for w in ws:
            by_start.setdefault(w["nodes"][0], []).append(w)
        starts = {w["nodes"][0] for w in ws}
        ends = {w["nodes"][-1] for w in ws}
        heads = [w for w in ws if w["nodes"][0] not in ends] or ws[:1]
        used, out = set(), []
        for h in sorted(heads, key=lambda w: w["id"]):
            if h["id"] in used:
                continue
            chain, cur = [], h
            while cur and cur["id"] not in used:
                used.add(cur["id"]); chain.append(cur)
                nxt = [w for w in by_start.get(cur["nodes"][-1], []) if w["id"] not in used]
                cur = nxt[0] if len(nxt) == 1 else None
            nodes = []
            for w in chain:
                nodes += w["nodes"] if not nodes else w["nodes"][1:]
            out.append({"way_ids": [w["id"] for w in chain], "nodes": nodes,
                        "pts": [self.nodes[n] for n in nodes if n in self.nodes],
                        "lanes": [w["tags"].get("lanes") for w in chain], "highway": [w["tags"].get("highway") for w in chain]})
        return out

    def junction_nodes(self, chain, own_ids):
        return [n for n in chain["nodes"] if len(self.node_ways.get(n, set()) - set(own_ids)) > 0]


def project(pts, cum, p):
    best = (1e18, 0.0)
    for i, (a, b) in enumerate(zip(pts, pts[1:])):
        dx, dy = b[0] - a[0], b[1] - a[1]
        L2 = dx * dx + dy * dy or 1e-12
        f = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / L2))
        x, y = a[0] + dx * f, a[1] + dy * f
        d = (x - p[0]) ** 2 + (y - p[1]) ** 2
        if d < best[0]:
            best = (d, cum[i] + f * math.sqrt(L2))
    return math.sqrt(best[0]), best[1]


def clip(pts, cum, s0, s1):
    out = [point_at(pts, cum, s0)]
    out += [p for p, c in zip(pts, cum) if s0 < c < s1]
    out.append(point_at(pts, cum, s1))
    return out


# ------------------------------------------------------------------ elevation
class Elevation:
    """Z from the existing v3 corridor collision asphalt (the drivable surface players already use), falling back to the
    corridor terrain heightmap. Smoothed along chainage (window `smooth_m`) to remove triangle facets."""

    def __init__(self):
        self.tris, self.grid = [], {}
        self.cell = 20.0
        tm = json.loads((TERRAIN / "terrain_manifest.json").read_text(encoding="utf-8-sig"))
        self.tm = tm
        import array
        self.hm = array.array("H"); self.hm.frombytes((TERRAIN / tm["files"]["heightmap_r16"]).read_bytes())

    def load_area(self, x0, y0, x1, y1):
        for f in sorted(glob.glob(str(V3_COL / "*.json"))):
            d = json.loads(Path(f).read_text())
            b = d["meta"]["bounds_enu_m"]
            if b[2] < x0 or b[0] > x1 or b[3] < y0 or b[1] > y1:
                continue
            ld = d["drivable_layers"].get("asphalt")
            if not ld:
                continue
            ox, oy = ld["origin"]
            for t in ld["t"]:
                P = [(ld["v"][k][0] + ox, ld["v"][k][1] + oy, ld["v"][k][2]) for k in t]
                k = len(self.tris); self.tris.append(P)
                xs = [p[0] for p in P]; ys = [p[1] for p in P]
                for gx in range(int(math.floor(min(xs) / self.cell)), int(math.floor(max(xs) / self.cell)) + 1):
                    for gy in range(int(math.floor(min(ys) / self.cell)), int(math.floor(max(ys) / self.cell)) + 1):
                        self.grid.setdefault((gx, gy), []).append(k)

    def asphalt_z(self, x, y):
        best = None
        for k in self.grid.get((int(math.floor(x / self.cell)), int(math.floor(y / self.cell))), ()):
            (x1, y1, z1), (x2, y2, z2), (x3, y3, z3) = self.tris[k]
            den = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3)
            if abs(den) < 1e-12:
                continue
            l1 = ((y2 - y3) * (x - x3) + (x3 - x2) * (y - y3)) / den
            l2 = ((y3 - y1) * (x - x3) + (x1 - x3) * (y - y3)) / den
            if l1 >= -1e-4 and l2 >= -1e-4 and 1 - l1 - l2 >= -1e-4:
                z = l1 * z1 + l2 * z2 + (1 - l1 - l2) * z3
                best = z if best is None else max(best, z)
        return best

    def terrain_z(self, x, y):
        b = self.tm["bounds_local_m"]; vx = self.tm["vertices_x"]
        fi, fj = (x - b["x_min"]) / 4.0, (b["y_max"] - y) / 4.0
        i, j = int(fi), int(fj)
        if i < 0 or j < 0 or i + 1 >= vx or j + 1 >= self.tm["vertices_y"]:
            return None
        a, c = fi - i, fj - j
        g = lambda ii, jj: self.hm[jj * vx + ii]
        h = (g(i, j) * (1 - a) + g(i + 1, j) * a) * (1 - c) + (g(i, j + 1) * (1 - a) + g(i + 1, j + 1) * a) * c
        return (h - 32768) / 64.0

    def profile(self, pts, step=2.0, smooth_m=20.0, pin_m=0.0):
        cum = cumulative(pts)
        n = max(2, int(cum[-1] / step) + 1)
        ss = [cum[-1] * k / (n - 1) for k in range(n)]
        raw, src = [], {"v3_asphalt": 0, "terrain": 0, "none": 0}
        for s in ss:
            x, y = point_at(pts, cum, s)
            z = self.asphalt_z(x, y)
            if z is not None:
                src["v3_asphalt"] += 1
            else:
                z = self.terrain_z(x, y)
                src["terrain" if z is not None else "none"] += 1
            raw.append(z)
        good = [z for z in raw if z is not None]
        fill = sum(good) / len(good) if good else 0.0
        raw = [fill if z is None else z for z in raw]
        w = max(1, int(smooth_m / step / 2))
        sm = []
        for i in range(n):
            a, b = max(0, i - w), min(n, i + w + 1)
            sm.append(sum(raw[a:b]) / (b - a))
        if pin_m > 0:
            # legacy interface: the end stations return to the unsmoothed source surface (the neighbouring v3 road)
            for i in range(n):
                d = min(ss[i], cum[-1] - ss[i])
                if d < pin_m:
                    u = d / pin_m; u = u * u * (3 - 2 * u)
                    sm[i] = raw[i] + (sm[i] - raw[i]) * u

        def z_of_s(s):
            if s <= 0:
                return sm[0]
            if s >= cum[-1]:
                return sm[-1]
            f = s / cum[-1] * (n - 1)
            i = int(f)
            return sm[i] + (sm[min(i + 1, n - 1)] - sm[i]) * (f - i)
        return z_of_s, src, (min(raw), max(raw))


# ------------------------------------------------------------------ segment assembly
def load_segments():
    """segments_m36.json plus (M3.7) every further registry/segments_m3*.json; segment IDs must be unique."""
    segs = json.loads((REGISTRY / "segments_m36.json").read_text(encoding="utf-8"))
    for f in sorted(REGISTRY.glob("segments_m3*.json")):
        if f.name == "segments_m36.json":
            continue
        for k, v in json.loads(f.read_text(encoding="utf-8"))["segments"].items():
            if k in segs["segments"]:
                raise ValueError("duplicate segment id %s in %s" % (k, f.name))
            segs["segments"][k] = v
    return segs


def synthetic_lines(spec):
    """explicitly SYNTHETIC lab geometry (labelled in every output)."""
    ox, oy = spec["origin_m"]
    L = spec["length_m"]
    kind = spec["shape"]
    pts = []
    if kind == "straight":
        ang = math.radians(spec.get("bearing_deg", 0.0))
        pts = [(ox + math.cos(ang) * s, oy + math.sin(ang) * s) for s in [k * 2.0 for k in range(int(L / 2) + 1)]]
    elif kind == "arc":
        R = spec["radius_m"]; a0 = math.radians(spec.get("start_bearing_deg", 0.0))
        cx, cy = ox - R * math.sin(a0), oy + R * math.cos(a0)
        n = int(L / 2) + 1
        for k in range(n):
            th = a0 + (L * k / (n - 1)) / R
            pts.append((cx + R * math.sin(th), cy - R * math.cos(th)))
    sep = spec["carriageway_separation_m"]
    # NE-bound = pts; opposite carriageway offset to the RIGHT of travel by sep, reversed
    cum = cumulative(pts)
    right = []
    for s in cum:
        p = point_at(pts, cum, s)
        t = ((point_at(pts, cum, min(cum[-1], s + 1))[0] - point_at(pts, cum, max(0, s - 1))[0]),
             (point_at(pts, cum, min(cum[-1], s + 1))[1] - point_at(pts, cum, max(0, s - 1))[1]))
        tl = math.hypot(*t) or 1.0
        right.append((p[0] + t[1] / tl * sep, p[1] - t[0] / tl * sep))
    zf = spec.get("z_m", 0.0); grade = spec.get("grade_pct", 0.0) / 100.0
    return pts, list(reversed(right)), (lambda s: zf + grade * s), (lambda s: zf + grade * (cum[-1] - s))


def build(segment_id, out_root, overrides=None):
    segs = load_segments()
    S = copy.deepcopy(segs["segments"][segment_id])
    overrides = overrides or {}
    profiles = load_profiles()
    prof_id = S["profile_id"]
    if overrides:
        # profile parameter overrides are applied to an in-memory copy of the PROFILE, never to geography
        P = profiles["profiles"][prof_id]
        for k, v in overrides.items():
            node = P
            parts = k.split(".")
            for p in parts[:-1]:
                node = node[int(p)] if isinstance(node, list) else node[p]
            last = parts[-1]
            if isinstance(node, list):
                node[int(last)] = v
            else:
                node[last] = v
        (REGISTRY / "_override_tmp.json").write_text(json.dumps(profiles), encoding="utf-8")
    import tricity.road_v4.section as SEC
    if overrides:
        SEC.load_profiles = lambda: json.loads((REGISTRY / "_override_tmp.json").read_text(encoding="utf-8"))
    report = {"segment_id": segment_id, "road_id": S["road_id"], "profile_id": prof_id, "factory": FACTORY_VERSION,
              "geography": S["geography"]["kind"], "synthetic": S["geography"]["kind"] == "synthetic", "overrides": overrides,
              "legacy_interfaces": S.get("legacy_interfaces")}
    LI = S.get("legacy_interfaces") or {}

    elev = Elevation()
    if S["geography"]["kind"] == "osm":
        G = S["geography"]
        osm = OsmRoads()
        chains = osm.chains(G["osm_name"], G.get("osm_name_aliases", ()))
        cx, cy = G["window_centre_local_m"]
        # the two chains closest to the window centre with opposite directions
        cand = []
        for ch in chains:
            pts = dedupe(ch["pts"])
            if len(pts) < 2:
                continue
            cum = cumulative(pts)
            d, s = project(pts, cum, (cx, cy))
            a, b = point_at(pts, cum, max(0, s - 5)), point_at(pts, cum, min(cum[-1], s + 5))
            cand.append((d, s, pts, cum, ch, math.atan2(b[1] - a[1], b[0] - a[0])))
        cand.sort(key=lambda c: c[0])
        A = cand[0]
        B = next(c for c in cand[1:] if math.cos(c[5] - A[5]) < -0.8)
        if math.cos(A[5] - math.radians(G["primary_bearing_deg"])) < 0:
            A, B = B, A
        L = G["length_m"]
        lines = []
        for tag, C in (("A", A), ("B", B)):
            d, s, pts, cum, ch, hd = C
            s0, s1 = max(0.0, s - L / 2), min(cum[-1], s + L / 2)
            raw = clip(pts, cum, s0, s1)
            sm = smooth_polyline(raw, step=2.0, iterations=2)
            lanes = int(next((x for x in ch["lanes"] if x), G.get("lanes_fallback", 2)))
            own = ch["way_ids"]
            jn = [n for n in osm.junction_nodes({"nodes": ch["nodes"]}, own)
                  if n in osm.nodes and s0 - 1 <= project(pts, cum, osm.nodes[n])[1] <= s1 + 1]
            lines.append({"tag": tag, "pts": sm, "s0": round(s0, 3), "lanes": lanes, "way_ids": own, "highway": sorted(set(h for h in ch["highway"] if h)),
                          "junction_nodes_in_window": jn, "osm_alignment_shift_max_m": round(max(project(raw, cumulative(raw), p)[0] for p in sm), 3)})
        xs = [p[0] for l in lines for p in l["pts"]]; ys = [p[1] for l in lines for p in l["pts"]]
        elev.load_area(min(xs) - 30, min(ys) - 30, max(xs) + 30, max(ys) + 30)
        for l in lines:
            l["z_of_s"], l["z_src"], l["z_range"] = elev.profile(l["pts"], pin_m=LI.get("z_pin_m", 0.0))
        report["osm"] = {"name": G["osm_name"], "snapshot": "Overpass fetch 2026-11-25T16:56:09Z (ODbL)",
                         "carriageways": [{k: v for k, v in l.items() if k not in ("pts", "z_of_s")} for l in lines]}
    else:
        a_pts, b_pts, za, zb = synthetic_lines(S["geography"])
        lines = [{"tag": "A", "pts": a_pts, "s0": 0.0, "lanes": S["geography"].get("lanes", 2), "z_of_s": za, "z_src": "synthetic"},
                 {"tag": "B", "pts": b_pts, "s0": 0.0, "lanes": S["geography"].get("lanes", 2), "z_of_s": zb, "z_src": "synthetic"}]

    # sections (with optional chainage transitions from the segment: lane-width lerp, marking section changes)
    trans = S.get("transitions", [])

    def section_fn(lanes, line_len):
        cache = {}

        def at(s):
            lw = None
            for tr in trans:
                if tr["param"] == "lane_width_m":
                    if s <= tr["s0"]:
                        lw = tr["from"]
                    elif s >= tr["s1"]:
                        lw = tr["to"]
                    else:
                        u = (s - tr["s0"]) / (tr["s1"] - tr["s0"])
                        u = u * u * (3 - 2 * u)                      # C1 Hermite (existing transition_rules)
                        lw = tr["from"] + (tr["to"] - tr["from"]) * u
            sl = None
            ro = LI.get("crossfall_runoff_m", 0.0)
            if ro > 0:
                # camber runoff at interfaces with the (flat) legacy v3 road: 0 % at the seam -> profile cross-fall over `ro` metres
                d = min(s, line_len - s)
                if d < ro:
                    u = max(0.0, d) / ro; u = u * u * (3 - 2 * u)
                    sl = profiles["profiles"][prof_id]["carriageway"]["cross_slope"]["pct"] * u
            key = (round(lw, 4) if lw else None, round(sl, 3) if sl is not None else None)
            if key not in cache:
                cache[key] = build_section(prof_id, lanes=lanes, lane_width=lw, cross_slope_pct=key[1])
            return cache[key]
        return at

    cws = []
    for l in lines:
        line = RoadLine(l["pts"], l["z_of_s"], s0=l["s0"])
        # M3.7: optional id_namespace keeps chunk/lane/interface IDs unique when one road is split into several windows
        cw_id = "%s_%s_%s" % (S["road_id"], S["id_namespace"], l["tag"]) if S.get("id_namespace") else "%s_%s" % (S["road_id"], l["tag"])
        cws.append(Carriageway(cw_id, line, section_fn(l["lanes"], line.length), {"lanes": l["lanes"], "tag": l["tag"]}))

    mreg = {m["id"]: m for m in load_markings()["markings"]}
    rule = next(r for r in load_markings()["application_rules"] if r["id"] == profiles["profiles"][prof_id]["markings"]["rule"])
    off = profiles["profiles"][prof_id]["markings"].get("surface_offset_m", 0.012)
    chunk_len = S.get("chunk_length_m", 50.0)
    out_dir = Path(out_root) / segment_id
    (out_dir / "chunks").mkdir(parents=True, exist_ok=True)
    for f in (out_dir / "chunks").glob("*.json"):
        f.unlink()
    chunk_index, marks_used = [], {}
    stats = {"triangles_visual": 0, "triangles_collision": 0, "triangles_markings": 0, "dashes": 0}
    for cw in cws:
        L = cw.line.length
        # chunk boundaries on the GLOBAL chainage grid of this carriageway
        g0, g1 = cw.line.s0, cw.line.s0 + L
        inner = [k * chunk_len for k in range(int(math.floor(g0 / chunk_len)) + 1, int(math.ceil(g1 / chunk_len)))]
        bounds = [g0] + [x for x in inner if g0 + 1e-3 < x < g1 - 1e-3] + [g1]      # no sliver chunks from float lengths
        sec_mid = cw.section_at(L / 2)
        # marking definitions for this carriageway
        # marking sections given per carriageway relative to its own travel: first_m / last_m metres of the window
        sect_ranges = []
        for r in S.get("marking_sections", []):
            if r.get("carriageway") not in (None, cw.meta["tag"]):
                continue
            if "last_m" in r:
                a0 = g1 - r["last_m"]
                if S.get("snap_marking_sections"):
                    # M3.7: start the section on a boundary of BOTH patterns (normal dash ends, section dash starts after a full gap) so
                    # no stub dash is left at the transition; moved earlier only, so the section never gets shorter than specified
                    mn, ms = mreg[rule["normal"]["lane_line"]], mreg[rule[r["section"]]["lane_line"]]
                    pn, ps_ = mn["dash_m"] + mn["gap_m"], ms["dash_m"] + ms["gap_m"]
                    per = pn * ps_ / (math.gcd(int(round(pn * 1000)), int(round(ps_ * 1000))) / 1000.0)
                    cand = math.floor((a0 - mn["dash_m"]) / per) * per + mn["dash_m"]
                    while (math.ceil(cand / ps_ - 1e-9) * ps_ - cand) < ms["gap_m"] - 1e-6:
                        cand -= per
                    a0 = cand
                sect_ranges.append({"g0": a0, "g1": g1 + 1e-6, "section": r["section"], "why": r.get("why")})
            elif "first_m" in r:
                sect_ranges.append({"g0": g0, "g1": g0 + r["first_m"], "section": r["section"], "why": r.get("why")})
            else:
                sect_ranges.append({"g0": g0 + r["from_m"], "g1": g0 + r["to_m"], "section": r["section"], "why": r.get("why")})
        report.setdefault("marking_sections_resolved", {})[cw.id] = [{k: (round(v, 3) if isinstance(v, float) else v) for k, v in r.items()} for r in sect_ranges]
        for ci, (a, b) in enumerate(zip(bounds, bounds[1:])):
            sa, sb = a - cw.line.s0, b - cw.line.s0
            forced = [sa, sb] + [r["g0"] - cw.line.s0 for r in sect_ranges] + [r["g1"] - cw.line.s0 for r in sect_ranges]
            # profile variation along chainage (camber runoff, lane-width transitions): 2 m global-grid stations inside those zones
            zones = []
            if LI.get("crossfall_runoff_m", 0.0) > 0:
                zones += [(0.0, LI["crossfall_runoff_m"]), (cw.line.length - LI["crossfall_runoff_m"], cw.line.length)]
            zones += [(tr["s0"], tr["s1"]) for tr in trans if tr["param"] == "lane_width_m"]
            for z0, z1 in zones:
                g = math.ceil((cw.line.s0 + max(z0, sa)) / 2.0) * 2.0
                while g - cw.line.s0 <= min(z1, sb) + 1e-9:
                    forced.append(g - cw.line.s0); g += 2.0
            stations = [s for s in cw.line.stations(base_step=1.0, max_step=10.0, tol=0.008, forced=forced) if sa - 1e-6 <= s <= sb + 1e-6]
            meshes = sweep_carriageway(cw, stations)
            marks = MeshBuf()
            # lane lines (dash pattern by marking section), median edge + shoulder edge lines
            n = cw.meta["lanes"]
            for j in range(1, n):
                for seg_lo, seg_hi, mid in _section_runs(a, b, sect_ranges, rule):
                    m = mreg[mid]
                    iv = dash_intervals(seg_lo, seg_hi, m.get("dash_m"), m.get("gap_m"), 0.0)
                    stats["dashes"] += len(iv)
                    marking_ribbons(cw, (lambda s, j=j: cw.section_at(s).lane_edges_t[j]), m["width_m"], iv, stations, off, marks)
                    marks_used[mid] = m["irc_ref"]
            me = mreg[rule["normal"]["median_edge"]]
            se = mreg[rule["normal"]["shoulder_edge"]]
            kerb_setback = me["params"]["min_setback_from_raised_kerb_face_m"]
            marking_ribbons(cw, lambda s: kerb_setback + me["width_m"] / 2, me["width_m"], [(a, b)], stations, off, marks)
            marking_ribbons(cw, lambda s: cw.section_at(s).asphalt_t1 - se["params"]["offset_from_pavement_edge_m"] - se["width_m"] / 2,
                            se["width_m"], [(a, b)], stations, off, marks)
            marks_used[me["id"]] = me["irc_ref"]
            cid = "%s_c%03d" % (cw.id, ci)
            doc = {"chunk_id": cid, "carriageway": cw.id, "g0": round(a, 4), "g1": round(b, 4), "stations": [round(s, 4) for s in stations],
                   "visual": {k: v.to_json() for k, v in meshes.items() if k != "__collision__"},
                   "collision": meshes["__collision__"].to_json(), "markings": marks.to_json(), "synthetic": report["synthetic"]}
            if cw is cws[0] and len(cws) > 1:
                med, centre, widths = median_fill(cws[0], cws[1], stations)
                doc["visual"]["median_soil"] = med.to_json()
                doc["collision_median"] = med.to_json()
                doc["median_centre"] = [[round(c, 3) for c in p] for p in centre]
                doc["median_width_m"] = [round(w, 3) for w in widths]
            stats["triangles_visual"] += sum(len(v["t"]) for v in doc["visual"].values())
            stats["triangles_collision"] += len(doc["collision"]["t"])
            stats["triangles_markings"] += len(doc["markings"]["t"])
            (out_dir / "chunks" / (cid + ".json")).write_text(json.dumps(doc, separators=(",", ":")), encoding="utf-8")
            chunk_index.append({"chunk_id": cid, "carriageway": cw.id, "g0": round(a, 4), "g1": round(b, 4), "stations": len(stations)})

    # lanes (mid-block foundation only)
    lanes_out = []
    for cw in cws:
        n = cw.meta["lanes"]
        L = cw.line.length
        ss = sorted(set([round(min(L, k * 5.0), 6) for k in range(int(L / 5.0) + 1)] + [round(L, 6)]))
        for j in range(n):          # j counted from the median; kerb index k = n-1-j (k=0 = kerbside/left lane, LHT)
            k = n - 1 - j
            samples = []
            for s in ss:
                sec = cw.section_at(s)
                tc = (sec.lane_edges_t[j] + sec.lane_edges_t[j + 1]) / 2
                x, y, z = cw.point(s, tc, cw.dz(s, tc))
                samples.append([round(x, 3), round(y, 3), round(z, 3)])
            lid = "LN_%s_K%d" % (cw.id, k)
            lanes_out.append({"lane_id": lid, "parent_road_id": S["road_id"], "carriageway": cw.id, "lane_index_from_kerb": k,
                              "direction": "with_polyline (travel)", "driving_side": "left",
                              "width_m": round(cw.section_at(L / 2).lane_width, 3), "start": samples[0], "end": samples[-1], "centreline": samples,
                              "speed_limit_kph": profiles["profiles"][prof_id]["traffic"].get("speed_kph"),
                              "speed_limit_confidence": profiles["profiles"][prof_id]["traffic"].get("speed_source", "C"),
                              "adjacent_lane_ids": [x for x in ("LN_%s_K%d" % (cw.id, k - 1) if k > 0 else None,
                                                                 "LN_%s_K%d" % (cw.id, k + 1) if k < n - 1 else None) if x],
                              "predecessors": [], "successors": [],
                              "connectivity_note": "mid-block only: segment ends connect to the legacy v3 network, NOT implemented in M3.6"})
    # roadside anchors (environment grammar, deterministic)
    road = _roadside(S, cws, profiles, out_dir)
    # interfaces at segment ends (boundary contract foundation)
    ifaces = []
    for cw in cws:
        for end, s in (("start", 0.0), ("end", cw.line.length)):
            p, tg, R, z = cw.frame(s)
            sec = cw.section_at(s)
            ifaces.append({"interface_id": "IF_%s_%s" % (cw.id, end), "carriageway": cw.id, "position": [round(p[0], 3), round(p[1], 3), round(z, 3)],
                           "tangent": [round(tg[0], 5), round(tg[1], 5)], "orientation_deg": round(math.degrees(math.atan2(tg[1], tg[0])), 3),
                           "profile_id": prof_id, "paved_width_m": round(sec.asphalt_t1, 3), "cross_slope_pct": round(sec.surface["slope"] * 100, 2),
                           "lane_endpoints": [l["start" if end == "start" else "end"] for l in lanes_out if l["carriageway"] == cw.id],
                           "collision_owner": "road_v4", "marking_owner": "road_v4", "streaming_dependency": "pilot persistent (M3.6)",
                           "neighbour": "legacy road_solver_v3 chunk (no contract yet)"})
    # footprint polygon (for clipping legacy geometry in the pilot map)
    foot = []
    for cw in cws:
        L = cw.line.length
        sec = cw.section_at(0)
        outer = sec.footpath_t[1] if sec.footpath_t[1] else sec.asphalt_t1
        foot.append([list(cw.point(s, outer + 0.5, 0)[:2]) for s in [L * k / 40 for k in range(41)]])
    (out_dir / "lanes.json").write_text(json.dumps({"schema": "tricity-lanes-v1", "lanes": lanes_out}, indent=1), encoding="utf-8")
    (out_dir / "interfaces.json").write_text(json.dumps({"schema": "tricity-road-interface-v1", "interfaces": ifaces}, indent=1), encoding="utf-8")
    (out_dir / "footprint.json").write_text(json.dumps({"outer_edges": foot}), encoding="utf-8")
    report.update(stats=stats, chunks=chunk_index, markings_used=marks_used, roadside_counts={k: len(v) for k, v in road.items()},
                  lanes=len(lanes_out), carriageway_lengths_m=[round(cw.line.length, 3) for cw in cws])
    blob = "".join((out_dir / "chunks" / (c["chunk_id"] + ".json")).read_text(encoding="utf-8") for c in chunk_index)
    report["content_sha256"] = hashlib.sha256(blob.encode("utf-8")).hexdigest()
    (out_dir / "manifest.json").write_text(json.dumps(report, indent=1, default=str), encoding="utf-8")
    if overrides:
        (REGISTRY / "_override_tmp.json").unlink(missing_ok=True)
    return report


def _section_runs(a, b, sect_ranges, rule):
    """split [a,b] by marking sections -> (lo, hi, lane_line_marking_id)."""
    cuts = sorted(set([a, b] + [r["g0"] for r in sect_ranges if a < r["g0"] < b] + [r["g1"] for r in sect_ranges if a < r["g1"] < b]))
    out = []
    for lo, hi in zip(cuts, cuts[1:]):
        mid = rule["normal"]["lane_line"]
        for r in sect_ranges:
            if r["g0"] <= (lo + hi) / 2 < r["g1"]:
                mid = rule[r["section"]]["lane_line"]
        out.append((lo, hi, mid))
    return out


def _roadside(S, cws, profiles, out_dir):
    import random
    env = profiles["environments"][profiles["profiles"][S["profile_id"]]["roadside"]["environment_id"]]
    out = {}
    cwA = cws[0]
    for layer in env["layers"]:
        name = layer["layer"]
        items = []
        rng = random.Random("%s|%s" % (S["road_id"], name))
        if layer["anchor"] in ("median_centre",) and len(cws) > 1:
            L = cwA.line.length
            g0 = cwA.line.s0
            sp, ph = layer["spacing_m"], layer.get("phase_m", 0.0)
            k = math.ceil((g0 - ph) / sp)
            while ph + k * sp <= g0 + L:
                s = ph + k * sp - g0
                med, centre, widths = median_fill(cwA, cws[1], [s])
                if widths[0] >= layer.get("min_median_width_m", 0.0):
                    p, tg, R, z = cwA.frame(s)
                    items.append({"pos": [round(c, 3) for c in centre[0]], "yaw_deg": round(math.degrees(math.atan2(tg[1], tg[0])), 2), "median_width_m": round(widths[0], 2)})
                k += 1
        elif layer["anchor"] in ("verge_centre", "gutter"):
            for cw in cws:
                L = cw.line.length
                sp = layer["spacing_m"]
                k = math.ceil(cw.line.s0 / sp)
                while k * sp <= cw.line.s0 + L:
                    s = k * sp - cw.line.s0
                    k += 1
                    if rng.random() < layer.get("skip_probability", 0.0):
                        continue
                    sec = cw.section_at(s)
                    if layer["anchor"] == "verge_centre":
                        sj = min(L, max(0.0, s + rng.uniform(-layer.get("jitter_m", 0.0), layer.get("jitter_m", 0.0))))
                        secj = cw.section_at(sj)
                        t = (secj.verge_t[0] + secj.verge_t[1]) / 2 + rng.uniform(-0.6, 0.6)
                        p = cw.point(sj, t, cw.dz(sj, secj.footpath_t[1] - 1e-6) - 0.05)
                    else:
                        t = (sec.gutter_t[0] + sec.gutter_t[1]) / 2
                        p = cw.point(s, t, cw.dz(s, t) + 0.002)
                    _, tg, R, z = cw.frame(s)
                    items.append({"pos": [round(c, 3) for c in p], "yaw_deg": round(math.degrees(math.atan2(tg[1], tg[0])) + (rng.uniform(0, 360) if name == "avenue_trees" else 0), 2),
                                  "scale": round(rng.uniform(0.9, 1.15), 3) if name == "avenue_trees" else 1.0, "carriageway": cw.id})
        out[name] = items
    (out_dir / "roadside.json").write_text(json.dumps({"schema": "tricity-roadside-v1", "environment_id": env and profiles["profiles"][S["profile_id"]]["roadside"]["environment_id"],
                                                      "confidence": env.get("confidence"), "layers": out}, indent=1), encoding="utf-8")
    return out


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("segment_id")
    ap.add_argument("--out", default=str(WC / "WorldData/Compiled_v4_highway"))
    ap.add_argument("--override", action="append", default=[], help="profile parameter override key=value (JSON value)")
    a = ap.parse_args()
    ov = {}
    for kv in a.override:
        k, v = kv.split("=", 1)
        ov[k] = json.loads(v)
    r = build(a.segment_id, a.out, ov)
    print(json.dumps({k: r[k] for k in ("segment_id", "road_id", "profile_id", "stats", "lanes", "carriageway_lengths_m", "content_sha256", "roadside_counts")}, indent=1))

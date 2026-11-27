"""Read-only geodata miner for Tricity Phase 4B Road Architecture."""
import json
import math
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(r"D:\uegame\amityhorror\WorldCompiler")
sys.path.insert(0, str(ROOT))
from tricity.geo import WorldFrame

wf = WorldFrame.from_config(ROOT / "config/tricity_regions.json")

corr = json.loads((ROOT / "WorldData/Raw/corridor_amity_sukhna/osm_corridor_arterials_landuse.json").read_text(encoding="utf-8"))
nodes = {}
ways = []
for el in corr["elements"]:
    if el["type"] == "node":
        nodes[el["id"]] = (el["lat"], el["lon"], el.get("tags", {}))
    elif el["type"] == "way":
        ways.append(el)

print(f"Corridor OSM: {len(nodes)} nodes, {len(ways)} ways")
hw_counts = Counter()
named = Counter()
roundabouts = []
for w in ways:
    t = w.get("tags", {})
    hw = t.get("highway")
    if hw:
        hw_counts[hw] += 1
        nm = t.get("name")
        if nm:
            named[nm] += 1
        if t.get("junction") == "roundabout":
            pts = [wf.to_local(nodes[n][1], nodes[n][0])[:2] for n in w.get("nodes", []) if n in nodes]
            if len(pts) >= 4:
                cx = sum(p[0] for p in pts) / len(pts)
                cy = sum(p[1] for p in pts) / len(pts)
                rad = sum(math.hypot(p[0] - cx, p[1] - cy) for p in pts) / len(pts)
                la, lo = nodes[w["nodes"][0]][:2]
                roundabouts.append((w["id"], nm, hw, round(rad, 1), round(cx, 1), round(cy, 1), round(la, 6), round(lo, 6)))

print("Corridor highway counts:", dict(hw_counts))
print("Corridor roundabouts count:", len(roundabouts))
print("Sample roundabouts (top 12 by radius):", sorted(roundabouts, key=lambda r: -r[3])[:12])
print("Top 40 named roads:", named.most_common(40))

targets = [
    "Madhya Marg", "Jan Marg", "Uttar Marg", "Purv Marg", "Himalaya Marg",
    "Dakshin Marg", "Vikas Marg", "Airport", "PR-7", "Sarovar Path",
    "Chandi Path", "Udyog Path", "Vigyan Path", "Shanti Path", "Vidya Path",
    "Himalaya", "Dakshin", "Kisan Bhawan", "Tribune", "Sukhna", "Morni", "Panchkula",
]
print("\n=== KEY NAMED CORRIDORS ===")
for tgt in targets:
    hits = [w for w in ways if tgt.lower() in (w.get("tags", {}).get("name", "") or "").lower()]
    if hits:
        w0 = hits[0]
        pts = [nodes[n][:2] for n in w0.get("nodes", []) if n in nodes]
        if pts:
            la, lo = pts[len(pts) // 2]
            x, y, _ = wf.to_local(lo, la)
            tg = w0.get("tags", {})
            print(
                f"  {tgt:16s}: {len(hits):3d} ways | osm_way_{w0['id']} | name={tg.get('name')!r} "
                f"| hw={tg.get('highway')} lanes={tg.get('lanes')} oneway={tg.get('oneway')} "
                f"width={tg.get('width')} maxspeed={tg.get('maxspeed')} | ({la:.6f},{lo:.6f}) enu=({x:.1f},{y:.1f})"
            )

# Inspect mohali_82a_amity and chandigarh_sukhna_stab road types and tags
for reg, rpath in [
    ("mohali_82a_amity", "WorldData/Compiled/mohali_82a_amity/roads.json"),
    ("chandigarh_sukhna_stab", "WorldData/Compiled/chandigarh_sukhna_stab/roads.json"),
]:
    rd = json.loads((ROOT / rpath).read_text(encoding="utf-8"))
    rc = Counter(r.get("highway") for r in rd["roads"])
    est_lanes = sum(1 for r in rd["roads"] if "lanes" in (r.get("estimated") or []))
    est_width = sum(1 for r in rd["roads"] if "width" in (r.get("estimated") or []))
    rnames = Counter(r.get("name") for r in rd["roads"] if r.get("name"))
    print(f"\n=== {reg} ({len(rd['roads'])} roads, {len(rd['segments'])} segs, {len(rd['intersections'])} ints) ===")
    print("  highways:", dict(rc))
    print(f"  estimated_lanes: {est_lanes}/{len(rd['roads'])}, estimated_width: {est_width}/{len(rd['roads'])}")
    print("  top names:", rnames.most_common(15))

# Also check Raw OSM for mohali_82a_amity and chandigarh_sukhna for traffic_signals, cycleway, sidewalk, surface tags
for reg, rawp in [
    ("mohali_82a_amity", "WorldData/Raw/mohali_82a_amity/osm_merged.json"),
    ("chandigarh_sukhna", "WorldData/Raw/chandigarh_sukhna/osm_merged.json"),
]:
    raw = json.loads((ROOT / rawp).read_text(encoding="utf-8"))
    sigs = [e for e in raw["elements"] if e["type"] == "node" and e.get("tags", {}).get("highway") == "traffic_signals"]
    cross = [e for e in raw["elements"] if e["type"] == "node" and e.get("tags", {}).get("highway") == "crossing"]
    buses = [e for e in raw["elements"] if e["type"] == "node" and e.get("tags", {}).get("highway") == "bus_stop"]
    cw = [e for e in raw["elements"] if e["type"] == "way" and (e.get("tags", {}).get("highway") == "cycleway" or e.get("tags", {}).get("cycleway"))]
    sw = [e for e in raw["elements"] if e["type"] == "way" and e.get("tags", {}).get("sidewalk")]
    surf = Counter(e.get("tags", {}).get("surface") for e in raw["elements"] if e["type"] == "way" and e.get("tags", {}).get("highway") and e.get("tags", {}).get("surface"))
    print(f"\n=== RAW OSM TAGS {reg} ===")
    print(f"  traffic_signals={len(sigs)}, crossing={len(cross)}, bus_stop={len(buses)}, cycleway_ways={len(cw)}, sidewalk_tagged={len(sw)}")
    print("  surfaces:", dict(surf))

# Check places_resolved & landmarks
places = json.loads((ROOT / "WorldData/places_resolved.json").read_text(encoding="utf-8"))["places"]
print(f"\n=== PLACES RESOLVED ({len(places)}) ===")
for p in places:
    print(f"  {p['city']:11s} {p['place']:20s} enu={p.get('local_m')} latlon=({p.get('lat')},{p.get('lon')})")

lms = json.loads((ROOT / "design/TricityMasterArchitecture/landmark_coordinate_registry.json").read_text(encoding="utf-8"))["landmarks"]
print(f"\n=== LANDMARKS ({len(lms)}) ===")
for l in lms:
    print(f"  {l.get('landmark_id', l.get('id')):24s} {l.get('name'):32s} mt={l.get('macro_tile')} enu={l.get('local_m')} conf={l.get('confidence')}")

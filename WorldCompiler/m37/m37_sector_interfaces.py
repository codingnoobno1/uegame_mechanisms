"""M3.7F sector connection interfaces + streaming/ownership manifest (offline, data contract only).
    python -I m37/m37_sector_interfaces.py <config>  -> WorldData/M37/<config>/sector_interfaces.json

One record per V4 window end that meets a kept legacy junction (the place a sector road joins the corridor). Fields follow the brief:
sector id, corridor id, junction id, entry position/tangent/height/cross-slope, lane endpoints, road profile, collision + marking
ownership, streaming anchor, asset dependencies, and content ownership (highway / sector roads / buildings / vegetation / proxies).
Sector IDs are NOT invented: no sector polygons exist in the project data, so each side is recorded as UNRESOLVED with the evidence
available (registry building classes on that side). Tribune Chowk is the OSM roundabout (junction=roundabout, NH5).
"""
import collections
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import m37_world as W  # noqa: E402

JUNCTIONS = {   # verified from OSM (m37 corridor planning, aliased A-chainage)
    "J_PM_SECTOR_CROSSING": {"a_s_range": [2621.2, 2742.9], "osm": "two tertiary crossings (A-s 2648/2657 and 2703/2712) + trunk_link slips (A 2621.2, B 2742.9)",
                             "kept_as": "legacy road_solver_v3 junction (traversable, not regenerated)"},
    "J_PM_TRIBUNE_CHOWK": {"a_s_range": [3286.8, 3374.2], "osm": "Tribune Chowk roundabout ways 129450481, 1215033747, 1215089855, 1215094082, 1215094083, 1216226535, 1216226536, 1216226545 (junction=roundabout, ref NH5) + trunk_link slips",
                           "kept_as": "legacy road_solver_v3 junction (traversable, not regenerated)"},
    "J_PM_B_SIDE_ROAD": {"a_s_range": [2217.8, 2217.8], "osm": "tertiary side road joining carriageway B only (left-in/left-out)", "kept_as": "legacy"},
}


def main(name):
    cfg = W.load_cfg(name)
    wd = cfg["wd"]
    blds = json.loads((wd / "context/buildings.json").read_text(encoding="utf-8"))
    vi = json.loads((wd / "vegetation/vegetation_index.json").read_text(encoding="utf-8"))
    bi = json.loads((wd / "buildings/buildings_index.json").read_text(encoding="utf-8"))
    recs = []
    for seg in cfg["segments"]:
        man = json.loads((W.V4 / seg / "manifest.json").read_text(encoding="utf-8"))
        s0A = next(c for c in man["osm"]["carriageways"] if c["tag"] == "A")["s0"]
        LA = man["carriageway_lengths_m"][0]
        for itf in json.loads((W.V4 / seg / "interfaces.json").read_text(encoding="utf-8"))["interfaces"]:
            cw = itf["carriageway"]; tag = cw[-1]
            end = "start" if itf["interface_id"].endswith("_start") else "end"
            a_s = (s0A if end == "start" else s0A + LA) if tag == "A" else None
            p = itf["position"]
            jid = None
            for j, J in JUNCTIONS.items():
                if a_s is not None and (J["a_s_range"][0] - 60 <= a_s <= J["a_s_range"][1] + 60):
                    jid = j
            if jid is None:
                # B ends: nearest junction by A-chainage of the matching A end of the same window
                other = (s0A if end == "end" else s0A + LA)
                for j, J in JUNCTIONS.items():
                    if J["a_s_range"][0] - 60 <= other <= J["a_s_range"][1] + 60:
                        jid = j
            t = itf["tangent"]; nL = (-t[1], t[0])
            sides = {}
            for side, sg in (("left_of_travel", 1), ("right_of_travel", -1)):
                cls = collections.Counter()
                for b in blds:
                    dx, dy = b["centroid"][0] - p[0], b["centroid"][1] - p[1]
                    if math.hypot(dx, dy) < 250 and (dx * nL[0] + dy * nL[1]) * sg > 15:
                        cls[b["class"]] += 1
                sides[side] = {"sector_id": "UNRESOLVED", "evidence_building_classes_within_250m": dict(cls)}
            veg_cells = sorted(c for c in vi["cells"] if math.hypot(int(c.split("_")[1]) * vi["cell_m"] + 32 - p[0], int(c.split("_")[2]) * vi["cell_m"] + 32 - p[1]) < 200)
            bld_chunks = sorted(c for c in bi["chunks"] if math.hypot(int(c.split("_")[1]) * 64 + 32 - p[0], int(c.split("_")[2]) * 64 + 32 - p[1]) < 200)
            recs.append({
                "interface_id": "SCI_" + itf["interface_id"][3:], "corridor_id": "COR_CHD_PURV_MARG", "window_segment": seg, "junction_id": jid,
                "junction_evidence": JUNCTIONS.get(jid), "sectors": sides,
                "entry": {"position_local_m": p, "position_unreal_cm": [p[0] * 100, -p[1] * 100, p[2] * 100], "tangent": t, "orientation_deg": itf["orientation_deg"],
                          "height_m": p[2], "cross_slope_pct": itf["cross_slope_pct"], "paved_width_m": itf["paved_width_m"]},
                "lane_endpoints": itf["lane_endpoints"], "road_profile": itf["profile_id"],
                "collision_owner": {"window": "road_v4 (" + seg + ")", "beyond_interface": "legacy road_solver_v3 collision chunk (kept)"},
                "marking_owner": {"window": "road_v4", "beyond_interface": "legacy v3 (to be replaced by the M3.8 junction model)"},
                "streaming_anchor": {"proposal": "ATricitySectorAnchor at the junction centroid, EntranceLocation = this entry position",
                                     "status": "NOT placed in M3.7 maps (sector footprints unknown); EXP01 anchor/Data Layer concept preserved"},
                "content_ownership": {"highway": "road_v4 chunks of " + seg, "sector_roads": "legacy v3 junction chunks", "buildings": bld_chunks,
                                      "detailed_vegetation": veg_cells, "distant_proxies": "none generated in M3.7"},
                "asset_dependencies": ["/Game/Tricity_UT/Experiments/M37/Meshes/%s/SM_V4Vis_<chunk>" % seg, "/Game/Tricity_UT/Experiments/M37/Materials/MI_M37_*"]})
    out = {"schema": "tricity-sector-connection-interface-v1", "config": name, "interfaces": recs,
           "notes": "Lane connectivity across the junction is NOT implemented (M3.8). Records are complete data contracts for the future GeoWorld Runtime/Junctions modules."}
    (wd / "sector_interfaces.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    print("interfaces", len(recs), collections.Counter(r["junction_id"] for r in recs))


if __name__ == "__main__":
    main(sys.argv[1])

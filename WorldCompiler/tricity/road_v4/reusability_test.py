"""M3.6 architectural acceptance test (offline):
 1. the SAME compiler + SAME profile generates a second, different geographic segment (Himalaya Marg) with no manual mesh work;
 2. changing a PROFILE parameter regenerates compatible geometry while the geographic road id, lane ids and chunk ids stay stable.
    python -I tricity/road_v4/reusability_test.py  -> WorldData/Compiled_v4_highway/REUSABILITY_REPORT.json
"""
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC = HERE.parents[1]
OUT = WC / "WorldData/Compiled_v4_highway"
TMP = WC / "WorldData/_reusability_tmp"


def compile_seg(seg, out, overrides=()):
    cmd = [sys.executable, "-I", str(HERE / "compile_v4.py"), seg, "--out", str(out)]
    for o in overrides:
        cmd += ["--override", o]
    subprocess.run(cmd, check=True, capture_output=True)
    d = Path(out) / seg
    man = json.loads((d / "manifest.json").read_text(encoding="utf-8"))
    lanes = json.loads((d / "lanes.json").read_text(encoding="utf-8"))["lanes"]
    return man, lanes, d


def asphalt_width(d):
    import glob
    doc = json.loads(Path(sorted(glob.glob(str(d / "chunks" / "*_A_c001.json")))[0]).read_text(encoding="utf-8"))
    uv1 = doc["visual"]["asphalt"]["uv1"]
    return round(max(u[1] for u in uv1) - min(u[1] for u in uv1), 4)


def footpath_width(d):
    import glob, math
    doc = json.loads(Path(sorted(glob.glob(str(d / "chunks" / "*_A_c001.json")))[0]).read_text(encoding="utf-8"))
    v = doc["visual"]["footpath"]["v"]
    return round(math.dist(v[0][:2], v[1][:2]), 4)


def main():
    rep = {"schema": "tricity-road-v4-reusability", "tests": {}}
    base, base_lanes, dbase = compile_seg("PURV_MARG_PILOT_A", OUT)
    him, him_lanes, dhim = compile_seg("HIMALAYA_MARG_PROOF", OUT)
    rep["tests"]["second_segment_same_profile"] = {
        "pass": him["profile_id"] == base["profile_id"] and him["road_id"] != base["road_id"] and him["content_sha256"] != base["content_sha256"],
        "segment_1": {"road_id": base["road_id"], "osm": base["osm"]["name"], "lengths_m": base["carriageway_lengths_m"], "sha": base["content_sha256"]},
        "segment_2": {"road_id": him["road_id"], "osm": him["osm"]["name"], "lengths_m": him["carriageway_lengths_m"], "sha": him["content_sha256"],
                      "junctions_in_window": [c["junction_nodes_in_window"] for c in him["osm"]["carriageways"]],
                      "z_sources": [c["z_src"] for c in him["osm"]["carriageways"]]},
        "manual_mesh_work": "none (same compile command, different geography entry)"}
    # profile change: footpath 2.0 -> 2.5 m and cross-fall 2.5 -> 2.0 %
    ov = ['bands_from_median_outward.5.width_m=2.5', 'carriageway.cross_slope.pct=2.0']
    chg, chg_lanes, dchg = compile_seg("PURV_MARG_PILOT_A", TMP, ov)
    ids_same = [l["lane_id"] for l in chg_lanes] == [l["lane_id"] for l in base_lanes]
    chunks_same = [c["chunk_id"] for c in chg["chunks"]] == [c["chunk_id"] for c in base["chunks"]]
    rep["tests"]["profile_change_propagates"] = {
        "pass": chg["road_id"] == base["road_id"] and ids_same and chunks_same and chg["content_sha256"] != base["content_sha256"]
                and abs(footpath_width(dchg) - 2.5) < 0.01 and abs(footpath_width(dbase) - 2.0) < 0.01,
        "overrides": ov, "road_id_before_after": [base["road_id"], chg["road_id"]], "lane_ids_unchanged": ids_same, "chunk_ids_unchanged": chunks_same,
        "footpath_width_before_after_m": [footpath_width(dbase), footpath_width(dchg)],
        "asphalt_lateral_extent_before_after_m": [asphalt_width(dbase), asphalt_width(dchg)],
        "sha_before_after": [base["content_sha256"], chg["content_sha256"]],
        "geography_untouched": "segments_m36.json not modified; overrides applied to an in-memory profile copy"}
    rep["pass"] = all(t["pass"] for t in rep["tests"].values())
    (OUT / "REUSABILITY_REPORT.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    print(json.dumps(rep, indent=1))


if __name__ == "__main__":
    main()

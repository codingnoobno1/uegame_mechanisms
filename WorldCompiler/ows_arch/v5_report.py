"""V5 HLOD lab: per-step evidence report (source hashes, dependency invalidation, HLOD rebuild scope, cooked hashes, patch containers).
  python v5_report.py <V5 root> <step>      (step = setup | s1..s7)
Writes <root>/<step>/report.json + report.md, appends a change-registry record; for setup also picks the s7 neighbour.
"""
import glob
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import registry_log  # noqa: E402

ROOT, STEP = sys.argv[1], sys.argv[2]
ORDER = ["setup", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "restore"]
PREV = ORDER[ORDER.index(STEP) - 1] if STEP != "setup" else None
TAG = lambda s: "H0" if s == "setup" else s  # noqa: E731
EV = os.path.join(ROOT, STEP)
SHIP = r"D:\uegame\amityhorror_build\ShippingEvidence"
BID = "ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7"
DESC = {"setup": "baseline: PG + neighbours, HLOD package v1", "s1": "interior furniture update (furniture v3)",
        "s2": "interior lighting update (lighting v3)", "s3": "mission-only update", "s4": "PG exterior colour (palette 0->2)",
        "s5": "PG exterior silhouette (rooftop water tanks)", "s6": "HLOD-only optimisation (HLOD package v2)",
        "s7": "neighbourhood: one neighbour's exterior colour", "restore": "rollback of s4/s5/s7 exterior changes (pre-V5 overrides)"}
EXPECT = {  # what the architecture predicts may change (doc 18) - anything else is a violation
    "s1": {"src": ["Interiors/L_INT_749b7532"], "hlod_rebuilt": "none"},
    "s2": {"src": ["Interiors/L_INT_749b7532"], "hlod_rebuilt": "none"},
    "s3": {"src": ["Missions/L_MIS_749b7532"], "hlod_rebuilt": "none"},
    "s4": {"src": ["Buildings/Pilot/SM_OWS_749b7532"], "hlod_rebuilt": "pg_cluster_and_parents"},
    "s5": {"src": ["Buildings/Pilot/SM_OWS_749b7532"], "hlod_rebuilt": "pg_cluster_and_parents"},
    "s6": {"src": ["HLOD/HL_EOW_"], "hlod_rebuilt": "layer"},
    "s7": {"src": ["Buildings/Pilot/SM_OWS_"], "hlod_rebuilt": "neighbour_cluster_and_parents"},
}


def load(p, default=None):
    return json.load(open(p, encoding="utf-8-sig")) if os.path.exists(p) else default


def snap_diff(name):
    a, b = load(os.path.join(ROOT, PREV or "", name)), load(os.path.join(EV, name))
    if not b:
        return None
    if not a:
        return {"files": len(b["files"])}
    A, Bf = a["files"], b["files"]
    return {"changed": sorted(k for k in A.keys() & Bf.keys() if A[k][0] != Bf[k][0]), "added": sorted(Bf.keys() - A.keys()),
            "removed": sorted(A.keys() - Bf.keys())}


inv = (load(os.path.join(EV, "inventory.json")) or {}).get("inventory", [])
by_pkg = {}
for row in inv:
    pkg = row.get("actor_package", "")
    rel = pkg.split("EOW_HLODLab_WP/", 1)[-1] if "EOW_HLODLab_WP/" in pkg else None
    if rel:
        by_pkg[rel + ".uasset"] = row
hlod_actors = [r for r in inv if "HLOD" in r.get("native_class", "") and "WorldPartitionHLOD" in r.get("native_class", "")]


def classify(files):
    out = {"hlod_actor": [], "building_actor": [], "other_actor": [], "unknown": []}
    for f in files:
        row = by_pkg.get(f)
        if row is None:
            out["unknown"].append(f)
        elif "WorldPartitionHLOD" in row.get("native_class", ""):
            out["hlod_actor"].append(row.get("label") or f)
        elif (row.get("label") or "").startswith("HL_"):
            out["building_actor"].append(row.get("label"))
        else:
            out["other_actor"].append(row.get("label") or f)
    return out


log = os.path.join(EV, "hlod_build.log")
hl = {"not_rebuilt": [], "built_lines": [], "errors": []}
if os.path.exists(log):
    for line in open(log, encoding="utf-8", errors="replace"):
        m = re.search(r'HLOD actor "([^"]+)" doesn\'t need to be rebuilt', line)
        if m:
            hl["not_rebuilt"].append(m.group(1))
        m2 = re.search(r"HLOD actor (\S+) was modified, saving", line)     # UE 5.3 WorldPartitionHLODsBuilder: package rewritten
        if m2:
            hl["built_lines"].append(m2.group(1))
        m3 = re.search(r"World contains (\d+) HLOD actors", line)
        if m3:
            hl["total"] = int(m3.group(1))
        if "Error:" in line:
            hl["errors"].append(line.strip()[-200:])

rep = {"step": STEP, "change": DESC[STEP], "previous": PREV, "inventory_actors": len(inv), "hlod_actors": len(hlod_actors),
       "hlod_layers": sorted({r.get("hlod_layer", "") for r in inv if r.get("hlod_layer") and r.get("hlod_layer") != "None"}),
       "hlod_build": {"total": hl.get("total"), "modified_saved": len(hl["built_lines"]), "modified_labels": hl["built_lines"],
                      "not_rebuilt": len(hl["not_rebuilt"]), "not_rebuilt_labels": hl["not_rebuilt"], "errors": hl["errors"][:20]},
       "src_ows": snap_diff("src_ows.json"), "src_external_actors": snap_diff("src_extactors.json"), "src_external_objects": snap_diff("src_extobjects.json")}
ext = rep["src_external_actors"] or {}
if PREV:
    rep["external_actor_changes_classified"] = classify(ext.get("changed", []) + ext.get("added", []))
    rep["external_actor_removed"] = len(ext.get("removed", []))
# cooked hashes + patch containers
ck_a, ck_b = load(os.path.join(SHIP, "V5_" + TAG(PREV), "cooked_snapshot.json")) if PREV else None, load(os.path.join(SHIP, "V5_" + TAG(STEP), "cooked_snapshot.json"))
if ck_a and ck_b:
    A, Bc = ck_a["files"], ck_b["files"]
    ch = sorted(k for k in A.keys() & Bc.keys() if A[k][0] != Bc[k][0])
    ad, rm = sorted(Bc.keys() - A.keys()), sorted(A.keys() - Bc.keys())
    real = [k for k in ch + ad if "/Metadata/" not in k]
    rep["cooked"] = {"changed": ch, "added": ad, "removed": rm, "content_changed_or_added": real,
                     "content_bytes": sum(Bc[k][1] for k in real), "files_total": len(Bc)}
paks = glob.glob(os.path.join(ROOT, "pkg_" + TAG(STEP) + ("_patch" if PREV else ""), "Windows", "amityhorror", "Content", "Paks", "*"))
rep["paks"] = {os.path.basename(p): os.path.getsize(p) for p in paks}
rep["patch_containers"] = {k: v for k, v in rep["paks"].items() if re.search(r"_P\.(pak|utoc|ucas)$", k)}
rep["patch_bytes"] = sum(rep["patch_containers"].values())
# verdict against the prediction
if STEP in EXPECT:
    ex = EXPECT[STEP]
    srcch = [k for k in (rep["src_ows"] or {}).get("changed", []) + (rep["src_ows"] or {}).get("added", [])]
    unexpected_src = [k for k in srcch if not any(e in k for e in ex["src"]) and "/Maps/EOW_HLODLab" not in k and not k.startswith("Staging/") and not (STEP == "s3" and k == "Maps/EOW_Lab.umap")]
    hla = rep.get("external_actor_changes_classified", {})
    rep["verdict"] = {"expected_sources": ex["src"], "unexpected_source_changes": unexpected_src,
                      "building_actor_packages_changed": hla.get("building_actor", []),
                      "hlod_actor_packages_changed": hla.get("hlod_actor", []), "expected_hlod_scope": ex["hlod_rebuilt"]}
json.dump(rep, open(os.path.join(EV, "report.json"), "w"), indent=1)
md = ["# V5 %s — %s" % (STEP, DESC[STEP]), "",
      "- HLOD actors: %s; rebuilt+saved: %d %s; not rebuilt (hash unchanged): %d" % (rep["hlod_build"]["total"], rep["hlod_build"]["modified_saved"],
                                                                                     rep["hlod_build"]["modified_labels"][:10], rep["hlod_build"]["not_rebuilt"])]
if PREV:
    c = rep.get("external_actor_changes_classified", {})
    md.append("- external actor packages changed: HLOD %d %s · building %d · other %d · unknown %d" % (
        len(c.get("hlod_actor", [])), c.get("hlod_actor", [])[:8], len(c.get("building_actor", [])), len(c.get("other_actor", [])), len(c.get("unknown", []))))
    md.append("- source packages changed (OWS_Phase3A): %s" % ((rep["src_ows"] or {}).get("changed", []) + (rep["src_ows"] or {}).get("added", []))[:12])
if rep.get("cooked"):
    md.append("- cooked content changed/added: %d files, %s bytes" % (len(rep["cooked"]["content_changed_or_added"]), format(rep["cooked"]["content_bytes"], ",")))
md.append("- patch containers: %s (total %s bytes)" % (rep["patch_containers"], format(rep["patch_bytes"], ",")))
if rep.get("verdict"):
    md.append("- unexpected source changes: %s" % (rep["verdict"]["unexpected_source_changes"] or "none"))
open(os.path.join(EV, "report.md"), "w", encoding="utf-8").write("\n".join(md) + "\n")
print("\n".join(md))
if STEP == "setup":   # s7 neighbour: an existing pilot building 90-140 m from the PG (different 64 m HLOD cell)
    P3A = os.path.join(os.path.dirname(HERE), "design", "OpenWorldStreaming", "phase3a")
    pil = json.load(open(os.path.join(P3A, "pilot_prepared.json")))
    pg = next(b for b in pil["buildings"] if b["id"] == BID)
    placed = set((load(os.path.join(r"D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\batches", "hlodlab_report.json")) or {}).get("map", {}).get("building_ids", []))
    cands = [b for b in pil["buildings"] if b["id"] in placed and b["id"] not in pil["enterable"].values()
             and 90 <= math.dist(b["centroid_enu"], pg["centroid_enu"]) <= 140]
    if cands:
        nb = sorted(cands, key=lambda b: abs(math.dist(b["centroid_enu"], pg["centroid_enu"]) - 110))[0]
        open(os.path.join(EV, "neighbour.txt"), "w").write(nb["id"])
        print("s7 neighbour:", nb["id"], round(math.dist(nb["centroid_enu"], pg["centroid_enu"]), 1), "m")
registry_log.append({"component_id": BID if STEP != "s7" else "neighbourhood", "change_type": "v5_hlod_" + STEP, "description": DESC[STEP],
                     "hlod_actor_packages_changed": len((rep.get("external_actor_changes_classified") or {}).get("hlod_actor", [])),
                     "cooked_content_files": len((rep.get("cooked") or {}).get("content_changed_or_added", [])), "patch_bytes": rep["patch_bytes"],
                     "evidence": EV, "status": "done"})

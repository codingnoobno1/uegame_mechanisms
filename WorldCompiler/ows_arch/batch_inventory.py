"""Offline batch inventory + manifest seeding for existing Phase 3A assets (no Unreal needed).
Writes Saved/TricityCaptures/OWS_Phase3A/batches/asset_batches.json and seeds manifest.json (spec hashes)."""
import datetime
import hashlib
import json
import os
import sys
from collections import Counter, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ows_hash  # noqa: E402

WC = os.path.dirname(HERE)
P3A = os.path.join(WC, "design", "OpenWorldStreaming", "phase3a")
CONTENT = "D:/uegame/amityhorror/Content/Tricity_UT/OWS_Phase3A"
OUT = "D:/uegame/amityhorror/Saved/TricityCaptures/OWS_Phase3A/batches"
os.makedirs(OUT, exist_ok=True)
P = json.load(open(os.path.join(P3A, "pilot_prepared.json")))
C = json.load(open(os.path.join(P3A, "construction_prepared.json")))
rep6 = set(P["representative_lod_set"].values())
refst = {r["id"] for r in P["buildings"] if r["road_id"] == P["reference_street"]} | set(P["enterable"].values())
con4, seen = set(), set()
for r in C["buildings"]:
    st = r.get("construction_stage")
    if st in (5, 7, 8, 9) and st not in seen:
        seen.add(st); con4.add(r["id"])
short = lambda i: i.replace("ovt_", "").split("-")[0].replace("osm_way_", "")  # noqa: E731
pil_by_short = {short(r["id"]): r for r in P["buildings"]}
con_by_short = {short(r["id"]): r for r in C["buildings"]}
fp = ows_hash.code_fingerprint()
inv, man = [], {"assets": {}, "seeded_from": "offline batch_inventory.py", "code_fingerprint": fp}
for dp, dn, fn in os.walk(CONTENT):
    for f in fn:
        if not f.endswith((".uasset", ".umap")):
            continue
        full = os.path.join(dp, f).replace("\\", "/")
        rel = full[len(CONTENT) + 1:]
        game = "/Game/Tricity_UT/OWS_Phase3A/" + rel.rsplit(".", 1)[0]
        stem = f.rsplit(".", 1)[0]
        e = {"asset": game, "bytes": os.path.getsize(full), "mtime": datetime.datetime.fromtimestamp(os.path.getmtime(full)).isoformat(timespec="seconds"),
             "sha256": hashlib.sha256(open(full, "rb").read()).hexdigest()}
        if rel.startswith("Materials/"):
            e["batch"] = "atlas"
        elif rel.startswith("Maps/"):
            e["batch"] = {"OWS_LODLab": "lodlab", "OWS_RefStreet": "refstreet"}.get(stem, "maps")
        elif rel.startswith("Context/"):
            e["batch"] = "context"
        elif rel.startswith("Ground/"):
            e["batch"] = "context_ground"
        elif rel.startswith("Buildings/Pilot/"):
            sid = stem.replace("SM_OWS_", "").split("_LOD")[0]
            rec = pil_by_short.get(sid)
            e["id"] = rec["id"] if rec else None
            e["batch"] = "rep6" if e["id"] in rep6 else ("refstreet" if e["id"] in refst else "pilot_rest")
            if "/LODSrc/" in rel:
                e["legacy_lodsrc"] = True          # old pipeline; removed when the parent is rebuilt by ows_batch_ue.py
            elif rec:
                e["spec_hash"] = ows_hash.spec_hash(rec, "Building", fp)
                man["assets"][game] = {"hash": e["spec_hash"], "id": rec["id"], "file_sha256": e["sha256"], "seeded": True}
        elif rel.startswith("Buildings/Construction/"):
            if "/Props/" in rel or stem in ("SM_OWS_BrickStack", "SM_OWS_SandPile"):
                e["batch"] = "con_rest"
            else:
                sid = stem.replace("SM_OWSC_", "").split("_LOD")[0]
                rec = con_by_short.get(sid)
                e["id"] = rec["id"] if rec else None
                e["batch"] = "con4" if e["id"] in con4 else "con_rest"
                if "/LODSrc/" in rel:
                    e["legacy_lodsrc"] = True
                elif rec:
                    e["spec_hash"] = ows_hash.spec_hash(rec, "Construction", fp)
                    man["assets"][game] = {"hash": e["spec_hash"], "id": rec["id"], "file_sha256": e["sha256"], "seeded": True}
        else:
            e["batch"] = "other"
        inv.append(e)
by = defaultdict(lambda: {"assets": 0, "bytes": 0, "legacy_lodsrc": 0})
for e in inv:
    b = by[e["batch"]]
    b["assets"] += 1
    b["bytes"] += e["bytes"]
    b["legacy_lodsrc"] += 1 if e.get("legacy_lodsrc") else 0
missing = {"rep6": sorted(rep6 - {e.get("id") for e in inv if e.get("spec_hash")}),
           "con4": sorted(con4 - {e.get("id") for e in inv if e.get("spec_hash")})}
json.dump({"generated": datetime.datetime.now().isoformat(timespec="seconds"), "batches": dict(by), "missing_buildings": missing,
           "reference_street": P["reference_street"], "rep6": sorted(rep6), "con4": sorted(con4), "refstreet_ids": sorted(refst), "assets": inv},
          open(os.path.join(OUT, "asset_batches.json"), "w"), indent=1)
mpath = os.path.join(OUT, "manifest.json")
if os.path.exists(mpath):
    old = json.load(open(mpath))
    for k, v in old.get("assets", {}).items():
        man["assets"].setdefault(k, v)
json.dump(man, open(mpath, "w"), indent=1)
for k, v in sorted(by.items()):
    print("%-15s assets=%4d  %6.1f MB  legacy_lodsrc=%d" % (k, v["assets"], v["bytes"] / 1e6, v["legacy_lodsrc"]))
print("manifest seeded:", len(man["assets"]), "missing:", missing)

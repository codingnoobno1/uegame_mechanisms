"""View spec for OWS_LODLab (identical cameras for r.ForceLOD 0..3 runs).
  .venv/Scripts/python.exe ows_arch/ows_lodlab_views.py <run_dir>"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
P3A = os.path.join(os.path.dirname(HERE), "design", "OpenWorldStreaming", "phase3a")
slots = json.load(open(os.path.join(P3A, "lod_lab_slots.json")))["slots"]
recs = {r["id"]: r for r in json.load(open(os.path.join(P3A, "pilot_prepared.json")))["buildings"]}
recs.update({r["id"]: r for r in json.load(open(os.path.join(P3A, "construction_prepared.json")))["buildings"]})
CM = 100.0


def ue(x, y, z):
    return [round(x * CM, 1), round(-y * CM, 1), round(z * CM, 1)]


def edge_normal(rec, want):
    c = rec["centroid_enu"]
    w = [(p[0] - c[0], p[1] - c[1]) for p in rec["wall_loop_enu"]]
    we = rec["wall_edges"]
    cand = [i for i, e in enumerate(we) if e.get(want)]
    k = cand[0] if cand else max(range(len(w)), key=lambda i: math.dist(w[i], w[(i + 1) % len(w)]))
    a, b = w[k], w[(k + 1) % len(w)]
    L = math.dist(a, b)
    u = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    return (u[1], -u[0]), ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), bool(cand)


views = []
for sl in slots:
    rec = recs[sl["id"]]
    H = 3.6 + max(1, rec.get("floors") or 2) * 3.1
    n, mid, _ = edge_normal(rec, "front")
    tx, ty = sl["x"] + mid[0], sl["y"] + mid[1]
    def add(name, d, z, rot=0.0, nn=n, look_z=None):
        c, s = math.cos(math.radians(rot)), math.sin(math.radians(rot))
        vx, vy = nn[0] * c - nn[1] * s, nn[0] * s + nn[1] * c
        views.append({"name": "%s_%s" % (sl["label"], name), "loc": ue(tx + vx * d, ty + vy * d, z), "look_at": ue(tx, ty, look_z if look_z is not None else H * 0.45),
                      "fov": 60.0, "settle_s": 4.0, "measure_s": 2.0})
    add("front_25m", 25.0, 4.0)
    add("oblique_40m", 40.0, 12.0, rot=35.0)
    add("far_120m", 120.0, 10.0)
    if sl["label"] == "shop":
        add("signage_12m", 12.0, 3.0, look_z=3.2)
    pn, pmid, has_party = edge_normal(rec, "party")
    if has_party:
        tx2, ty2 = sl["x"] + pmid[0], sl["y"] + pmid[1]
        views.append({"name": "%s_partywall_20m" % sl["label"], "loc": ue(tx2 + pn[0] * 20, ty2 + pn[1] * 20, 5.0), "look_at": ue(tx2, ty2, H * 0.45),
                      "fov": 60.0, "settle_s": 4.0, "measure_s": 2.0})
run = sys.argv[1]
os.makedirs(run, exist_ok=True)
json.dump({"out_dir": run.replace("\\", "/"), "label": "lodlab", "warmup_s": 10.0, "probe_only": True, "block_physical_input": True,
           "lod_mesh_prefix": "SM_OWS", "views": views}, open(os.path.join(run, "spec_views.json"), "w"), indent=1)
print(len(views), "views")

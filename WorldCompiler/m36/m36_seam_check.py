"""M3.6: vertical step at every v3 <-> v4 interface, per lane (v4 lane endpoint z vs the legacy v3 collision surface z at the same XY).
    python -I m36_seam_check.py -> WorldCompiler/m36/M36_SEAM_CHECK.json"""
import glob
import json
import math
from pathlib import Path

WC = Path(__file__).resolve().parents[1]
IF = json.loads((WC / "WorldData/Compiled_v4_highway/PURV_MARG_PILOT_A/interfaces.json").read_text(encoding="utf-8"))["interfaces"]
tris = []
for f in glob.glob(str(WC / "WorldData/M36/context/collision_*.json")):
    d = json.loads(Path(f).read_text(encoding="utf-8"))
    for g in (d.get("drivable_layers") or {}, d.get("barrier_layers") or {}):
        if not isinstance(g, dict):
            continue
        for ln, ld in g.items():
            if not ld or not ld.get("t"):
                continue
            ox, oy = ld.get("origin", d["meta"]["origin_enu_m"]); V = ld["v"]
            tris += [(ln, [(V[k][0] + ox, V[k][1] + oy, V[k][2]) for k in t]) for t in ld["t"]]


def v3_z(x, y):
    best = None
    for ln, (a, b, c) in tris:
        if max(a[0], b[0], c[0]) < x or min(a[0], b[0], c[0]) > x or max(a[1], b[1], c[1]) < y or min(a[1], b[1], c[1]) > y:
            continue
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-12:
            continue
        l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
        l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
        if l1 >= 0 and l2 >= 0 and 1 - l1 - l2 >= 0:
            z = l1 * a[2] + l2 * b[2] + (1 - l1 - l2) * c[2]
            if best is None or z > best[0]:
                best = (z, ln)
    return best


rows = []
for i in IF:
    tg = i["tangent"]
    sgn = -1.0 if i["interface_id"].endswith("_start") else 1.0       # step 0.25 m outward from the v4 end onto the legacy road
    for k, p in enumerate(i["lane_endpoints"]):
        q = (p[0] + tg[0] * 0.25 * sgn, p[1] + tg[1] * 0.25 * sgn)
        hit = v3_z(*q)
        rows.append({"interface": i["interface_id"], "lane": k, "v4_z": p[2], "v3_z": round(hit[0], 4) if hit else None, "v3_layer": hit[1] if hit else None,
                     "step_m": round(abs(hit[0] - p[2]), 4) if hit else None})
steps = [r["step_m"] for r in rows if r["step_m"] is not None]
rep = {"schema": "m36-seam-check-v1", "rows": rows, "max_step_m": max(steps) if steps else None, "missing_v3_surface": sum(1 for r in rows if r["step_m"] is None),
       "note": "v4 end heights are pinned to the v3 surface sampled along the carriageway centre; remaining steps come from v3's own lateral shape vs the v4 0 % camber at the seam"}
(WC / "m36/M36_SEAM_CHECK.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
for r in rows:
    print(r)
print("max step", rep["max_step_m"], "missing", rep["missing_v3_surface"])

"""EXP-01 site probe: frame along Purv Marg beside block (16,27), highway edge, conflicts. Pure python."""
import json, math, sys
from pathlib import Path
W = Path(__file__).resolve().parents[1]
C = W / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna"
ROUTE_CELLS = {(15,24),(15,25),(16,25),(16,26),(17,26),(18,26),(18,27),(19,27),(19,28),(20,28),(20,29),(21,29),(22,29),(22,30)}
def cid(ix, iy): return "C252_%s%04d_%s%04d" % ("p" if ix >= 0 else "m", abs(ix), "p" if iy >= 0 else "m", abs(iy))
route = json.loads((W / "m35/m35_reverse_route.json").read_text())["waypoints_enu_xyz"]
pts = []
for a, b in zip(route, route[1:]):
    n = max(1, int(math.hypot(b[0]-a[0], b[1]-a[1]) / 2))
    pts += [(a[0]+(b[0]-a[0])*k/n, a[1]+(b[1]-a[1])*k/n) for k in range(n)]
bc = (4284.0, 7056.0)
i = min(range(len(pts)), key=lambda k: math.hypot(pts[k][0]-bc[0], pts[k][1]-bc[1]))
a, b = pts[max(0, i-60)], pts[min(len(pts)-1, i+60)]
ux, uy = b[0]-a[0], b[1]-a[1]; L = math.hypot(ux, uy); ux, uy = ux/L, uy/L
if ux < 0: ux, uy = -ux, -uy
vx, vy = -uy, ux
if (bc[0]-pts[i][0])*vx + (bc[1]-pts[i][1])*vy < 0: vx, vy = -vx, -vy
O = pts[i]
def to_uv(e, n): return ((e-O[0])*ux + (n-O[1])*uy, (e-O[0])*vx + (n-O[1])*vy)
print("origin", [round(c,2) for c in O], "u", (round(ux,4), round(uy,4)), "v", (round(vx,4), round(vy,4)), "dist to block centre", round(math.hypot(bc[0]-O[0], bc[1]-O[1]),1))
# rasterise drivable triangles (2 m) in uv
R = 2.0; occ = {}
for ix in range(13, 21):
    for iy in range(24, 32):
        f = C / "collision_chunks" / (cid(ix, iy) + ".json")
        if not f.exists(): continue
        d = json.loads(f.read_text())
        tag = "route" if (ix, iy) in ROUTE_CELLS else "other"
        for _, ld in d["drivable_layers"].items():
            ox, oy = ld["origin"]
            for t in ld["t"]:
                P = [to_uv(ld["v"][k][0]+ox, ld["v"][k][1]+oy) for k in t]
                u0, u1 = min(p[0] for p in P), max(p[0] for p in P); w0, w1 = min(p[1] for p in P), max(p[1] for p in P)
                if u1 < -400 or u0 > 400 or w1 < -80 or w0 > 500: continue
                (x1,y1),(x2,y2),(x3,y3) = P; den = (y2-y3)*(x1-x3)+(x3-x2)*(y1-y3)
                if abs(den) < 1e-9: continue
                for gu in range(int(math.floor(u0/R)), int(math.ceil(u1/R))+1):
                    for gv in range(int(math.floor(w0/R)), int(math.ceil(w1/R))+1):
                        px, py = gu*R, gv*R
                        l1 = ((y2-y3)*(px-x3)+(x3-x2)*(py-y3))/den; l2 = ((y3-y1)*(px-x3)+(x1-x3)*(py-y3))/den
                        if l1 >= -0.02 and l2 >= -0.02 and 1-l1-l2 >= -0.02:
                            occ.setdefault((gu, gv), set()).add(tag)
edges = []
for ub in range(-200, 200, 10):
    best = None
    for uu in range(ub, ub+10, 2):
        gu = uu//2; v = 0; run = 0; edge = None
        for gv in range(0, 60):
            if (gu, gv) in occ: run = 0
            else:
                run += 1
                if run >= 3: edge = (gv-2)*R; break
        if edge is not None: best = edge if best is None else max(best, edge)
    edges.append((ub, best))
print("highway edge v by u-bin:", edges)
ok = sorted(e for _, e in edges if e is not None and e < 40)
v0 = ok[int(0.9*(len(ok)-1))] + 5.0
print("v0 (sector start, incl 5 m footpath margin):", v0)
inside = [(k, v) for k, v in occ.items() if -200 <= k[0]*R <= 200 and v0 <= k[1]*R <= v0+400]
print("drivable cells inside sector: route-chunk", sum(1 for _, v in inside if "route" in v), "other", sum(1 for _, v in inside if "route" not in v))
# where route-chunk roads poke in (u ranges)
rc = sorted({int(k[0]*R//10*10) for k, v in inside if "route" in v})
print("u bins with real roads from route chunks:", rc)
json.dump({"origin_enu": O, "u": [ux, uy], "v": [vx, vy], "v0": v0, "edges": edges}, open(W/"exp01/site_probe.json", "w"), indent=1)

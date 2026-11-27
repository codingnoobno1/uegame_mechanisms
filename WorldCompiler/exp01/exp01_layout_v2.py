"""EXP-01 Phase 2 layout generator (v2 = v1 sector unchanged + parking openings, extended 2+ km crop, second frontage site).
Writes WorldData/EXP01/terrain_v2/ and WorldData/EXP01/exp01_layout_v2.json.

(v1 header follows) EXP-01 Phase 1 layout generator (pure Python, no Unreal).

Site: Purv Marg beside Tribune Chowk (82A-Sukhna corridor). Writes
  WorldData/EXP01/terrain/  cropped + sector-flattened heightmap/weightmaps + terrain_manifest.json
  WorldData/EXP01/exp01_layout.json  everything the UE builder places (ENU metres, z absolute metres)

Frame: u along Purv Marg (towards NE), v perpendicular into the sector (NW). Sector = u[-200,200] x v[V0, V0+400].
Same coordinates / heights / axes as LV_Tricity_FreeRoam_Arcade (Unreal X=E*100, Y=-N*100).
"""
import array
import json
import math
import random
from pathlib import Path

W = Path(__file__).resolve().parents[1]
C = W / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna"
OUT = W / "WorldData/EXP01"
SEED = 1101
PROBE = json.loads((W / "exp01/site_probe.json").read_text())
O = PROBE["origin_enu"]; U = PROBE["u"]; V = PROBE["v"]
V0 = 32.0                      # sector edge (probe: real drivable surface reaches v<=30 here)
SECT = 400.0
_rt = json.loads((W / "m35/m35_reverse_route.json").read_text())["waypoints_enu_xyz"]
RDENSE = []
for _a, _b in zip(_rt, _rt[1:]):
    _n = max(1, int(math.hypot(_b[0] - _a[0], _b[1] - _a[1]) / 5))
    RDENSE += [(_a[0] + (_b[0] - _a[0]) * k / _n, _a[1] + (_b[1] - _a[1]) * k / _n) for k in range(_n)]
ROUTE_CELLS = {(int(math.floor(p[0] / 252)), int(math.floor(p[1] / 252))) for p in RDENSE}   # every chunk the corridor route crosses
HW_U = (-2150.0, 650.0)       # v2: highway kept from 2.15 km before the sector to past Tribune Chowk (2 km distance views)
S2 = {"u0": -710.0, "u1": -570.0, "v_edge": -44.0, "v_far": -104.0}   # second frontage site (SE side of Purv Marg)


def enu(u, v): return (O[0] + u * U[0] + v * V[0], O[1] + u * U[1] + v * V[1])
def uv(e, n): return ((e - O[0]) * U[0] + (n - O[1]) * U[1], (e - O[0]) * V[0] + (n - O[1]) * V[1])
def cid(ix, iy): return "C252_%s%04d_%s%04d" % ("p" if ix >= 0 else "m", abs(ix), "p" if iy >= 0 else "m", abs(iy))


# ------------------------------------------------------------------ terrain crop
TM = json.loads((C / "terrain/terrain_manifest.json").read_text(encoding="utf-8-sig"))
VX, VY = TM["vertices_x"], TM["vertices_y"]
X0, Y1 = TM["bounds_local_m"]["x_min"], TM["bounds_local_m"]["y_max"]
HM = array.array("H"); HM.frombytes((C / "terrain/heightmap_u16.r16").read_bytes())


def h_at(e, n, H=HM, vx=VX, x0=X0, y1=Y1):
    fi, fj = (e - x0) / 4.0, (y1 - n) / 4.0
    i, j = int(math.floor(fi)), int(math.floor(fj)); a, b = fi - i, fj - j
    g = lambda ii, jj: H[jj * vx + ii]
    hv = (g(i, j) * (1 - a) + g(i + 1, j) * a) * (1 - b) + (g(i, j + 1) * (1 - a) + g(i + 1, j + 1) * a) * b
    return (hv - 32768) / 64.0


corners = [enu(u, v) for u in (-260.0, 650.0) for v in (-160.0, V0 + SECT + 120.0)]
corners += [p for p in RDENSE if HW_U[0] <= uv(*p)[0] <= HW_U[1] and abs(uv(*p)[1]) < 400]
corners = [q for p in corners for q in ((p[0] - 150, p[1] - 150), (p[0] + 150, p[1] + 150))]
e_lo, e_hi = min(c[0] for c in corners), max(c[0] for c in corners)
n_lo, n_hi = min(c[1] for c in corners), max(c[1] for c in corners)
i0 = int(math.floor((e_lo - X0) / 4.0)); j0 = int(math.floor((Y1 - n_hi) / 4.0))
nq = max(int(math.ceil((e_hi - e_lo) / 4.0)), int(math.ceil((n_hi - n_lo) / 4.0)))
comps = int(math.ceil(nq / 63.0)); nv = comps * 63 + 1
i0 = max(0, min(i0, VX - nv)); j0 = max(0, min(j0, VY - nv))
CE0, CN1 = X0 + i0 * 4.0, Y1 - j0 * 4.0                 # crop west edge / north edge (ENU m)
CROP = (CE0, CN1 - (nv - 1) * 4.0, CE0 + (nv - 1) * 4.0, CN1)   # e0, n0, e1, n1

# ------------------------------------------------------------------ chunks to reuse
def cell_hits_sector(ix, iy, margin=10.0):
    for a in range(11):
        for b in range(11):
            u, v = uv(ix * 252 + a * 25.2, iy * 252 + b * 25.2)
            if -200 - margin <= u <= 200 + margin and V0 - margin <= v <= V0 + SECT + margin:
                return True
            if S2["u0"] - margin <= u <= S2["u1"] + margin and S2["v_far"] - margin <= v <= S2["v_edge"] + 2:
                return True
    for (u, v) in ((-200, V0), (200, V0), (-200, V0 + SECT), (200, V0 + SECT)):
        e, nn = enu(u, v)
        if ix * 252 <= e < ix * 252 + 252 and iy * 252 <= nn < iy * 252 + 252:
            return True
    return False


sel = json.loads((W / "m35/freeroam_selection.json").read_text())["selection"]
have = {k: {e.get("chunk_id", Path(e["file"]).stem) for e in sel[k]} for k in ("visual", "collision", "foliage")}
have_fol = {Path(e["file"]).stem for e in sel["foliage"]}
keep = {"visual": [], "collision": [], "foliage": []}; excluded = []
for ix in range(int(CROP[0] // 252) - 1, int(CROP[2] // 252) + 1):
    for iy in range(int(CROP[1] // 252) - 1, int(CROP[3] // 252) + 1):
        if ix * 252 + 252 <= CROP[0] or ix * 252 >= CROP[2] or iy * 252 + 252 <= CROP[1] or iy * 252 >= CROP[3]:
            continue
        c = cid(ix, iy)
        if (ix, iy) not in ROUTE_CELLS and cell_hits_sector(ix, iy):
            excluded.append(c); continue
        for k in ("visual", "collision"):
            if c in have[k]: keep[k].append(c)
        if c in have_fol: keep["foliage"].append(c)

# collision triangles (route chunks near the entrance) for the entrance ramp profile
COLTRI = []
ASPH = []                      # asphalt-only triangles (carriageways, no median/kerb/pavement) for lane-centred spawns
for c in keep["collision"]:
    d = json.loads((C / "collision_chunks" / (c + ".json")).read_text())
    for _ln, ld in d["drivable_layers"].items():
        ox, oy = ld["origin"]
        for t in ld["t"]:
            P = [(ld["v"][k][0] + ox, ld["v"][k][1] + oy, ld["v"][k][2]) for k in t]
            if _ln == "asphalt":
                ASPH.append(P)
            us = [uv(p[0], p[1]) for p in P]
            near_sector = not (max(q[1] for q in us) < -20 or min(q[1] for q in us) > 60 or max(abs(q[0]) for q in us) > 400)
            near_s2 = not (max(q[1] for q in us) < -70 or min(q[1] for q in us) > 0 or max(q[0] for q in us) < S2["u0"] - 40 or min(q[0] for q in us) > S2["u1"] + 40)
            near_start = abs(min(q[1] for q in us)) < 30
            if not (near_sector or near_s2 or near_start):
                continue
            COLTRI.append(P)


def col_z(e, nn):
    best = None
    for (x1, y1, z1), (x2, y2, z2), (x3, y3, z3) in COLTRI:
        if e < min(x1, x2, x3) or e > max(x1, x2, x3) or nn < min(y1, y2, y3) or nn > max(y1, y2, y3):
            continue
        den = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3)
        if abs(den) < 1e-9: continue
        l1 = ((y2 - y3) * (e - x3) + (x3 - x2) * (nn - y3)) / den; l2 = ((y3 - y1) * (e - x3) + (x1 - x3) * (nn - y3)) / den
        if l1 >= -1e-3 and l2 >= -1e-3 and 1 - l1 - l2 >= -1e-3:
            z = l1 * z1 + l2 * z2 + (1 - l1 - l2) * z3
            best = z if best is None else max(best, z)
    return best


# plane: anchored to the real Purv Marg pavement height along the sector edge (GLO-30 is a surface model:
# buildings/trees add 2-8 m bumps, so the interior is levelled, not fitted to the noise)
EDGE = []
for uu in range(-200, 201, 10):
    zs = [col_z(*enu(uu, vv)) for vv in range(14, 30, 2)]
    zs = [z for z in zs if z is not None]
    if zs: EDGE.append((uu, max(zs)))
me = len(EDGE); mu = sum(e[0] for e in EDGE) / me; mz = sum(e[1] for e in EDGE) / me
bb = sum((e[0] - mu) * (e[1] - mz) for e in EDGE) / sum((e[0] - mu) ** 2 for e in EDGE); aa = mz - bb * mu
S = [(u, v, h_at(*enu(u, v))) for u in range(-200, 201, 8) for v in range(int(V0), int(V0 + SECT) + 1, 8)]
cc = sum((p[2] - aa - bb * p[0]) * (p[1] - V0) for p in S) / sum((p[1] - V0) ** 2 for p in S)
PL = [aa - cc * V0, bb, cc]
def plane(u, v): return PL[0] + PL[1] * u + PL[2] * v
fit_err = max(abs(p[2] - plane(p[0], p[1])) for p in S)
edge_err = max(abs(e[1] - plane(e[0], V0)) for e in EDGE)

# site 2 plane: anchored to the SE pavement edge of Purv Marg
EDGE2 = []
for uu in range(int(S2["u0"]), int(S2["u1"]) + 1, 10):
    zs = [col_z(*enu(uu, vv)) for vv in range(int(S2["v_edge"]) + 2, int(S2["v_edge"]) + 18, 2)]
    zs = [z for z in zs if z is not None]
    if zs: EDGE2.append((uu, max(zs)))
_m2 = len(EDGE2); _mu2 = sum(e[0] for e in EDGE2) / _m2; _mz2 = sum(e[1] for e in EDGE2) / _m2
_b2 = sum((e[0] - _mu2) * (e[1] - _mz2) for e in EDGE2) / max(1e-9, sum((e[0] - _mu2) ** 2 for e in EDGE2)); _a2 = _mz2 - _b2 * _mu2
PL2 = [_a2, _b2, 0.0]                         # level across v (the row is 60 m deep)
def plane2(u, v): return PL2[0] + PL2[1] * u
edge2_err = max(abs(e[1] - plane2(e[0], S2["v_edge"])) for e in EDGE2)


def flatten_w2(u, v):
    du = max(0.0, S2["u0"] - u, u - S2["u1"])
    if v > S2["v_edge"]:
        dv = v - S2["v_edge"]; reach = 4.0
    else:
        dv = max(0.0, S2["v_far"] - v); reach = 40.0
    d = math.hypot(du, dv) if du > 0 else dv
    if du > 0 and v <= S2["v_edge"]:
        reach = 40.0
    t = max(0.0, 1.0 - d / reach)
    return t * t * (3 - 2 * t)


def flatten_w(u, v):
    """1 inside the sector; blends to 0 over 60 m outside, but only 4 m on the highway side (v < V0)."""
    du = max(0.0, abs(u) - 200.0)
    if v < V0:
        dv = V0 - v; reach = 4.0
    else:
        dv = max(0.0, v - (V0 + SECT)); reach = 60.0
    if du > 0 and v >= V0:
        d = math.hypot(du, dv); reach = 60.0
    elif du > 0:
        d = math.hypot(du, dv); reach = 4.0
    else:
        d = dv
    t = max(0.0, 1.0 - d / reach)
    return t * t * (3 - 2 * t)


OUT_T = OUT / "terrain_v2"; OUT_T.mkdir(parents=True, exist_ok=True)
crop = array.array("H", [0]) * (nv * nv)
max_cut = 0.0
for j in range(nv):
    for i in range(nv):
        src = HM[(j0 + j) * VX + (i0 + i)]
        e, nn = CE0 + i * 4.0, CN1 - j * 4.0
        u, v = uv(e, nn)
        w = flatten_w(u, v); tgt = plane(u, v)
        w2 = flatten_w2(u, v)
        if w2 > w:
            w, tgt = w2, plane2(u, v)
        if w > 0:
            z0 = (src - 32768) / 64.0; z1 = z0 + (tgt - z0) * w
            max_cut = max(max_cut, abs(z1 - z0))
            src = max(0, min(65535, int(round(z1 * 64.0 + 32768))))
        crop[j * nv + i] = src
(OUT_T / "heightmap_u16.r16").write_bytes(crop.tobytes())
wms = {}
for name, ent in TM["files"]["weightmaps"].items():
    raw = (C / "terrain" / ent["file"]).read_bytes()
    out = bytearray(nv * nv)
    for j in range(nv):
        row = (j0 + j) * VX + i0
        out[j * nv:(j + 1) * nv] = raw[row:row + nv]
    # sector ground: grass inside the flattened sector (urban ground under the roads comes from road meshes)
    (OUT_T / ent["file"]).write_bytes(bytes(out)); wms[name] = {"file": ent["file"]}
HCROP = crop


def zt(e, nn):
    """terrain z of the CROPPED+flattened heightmap (what the EXP01 landscape will be)."""
    return h_at(e, nn, H=HCROP, vx=nv, x0=CE0, y1=CN1)


man = {"schema": "tricity-terrain-manifest-v1", "region": "exp01_tribune_chowk",
       "bounds_local_m": {"x_min": CROP[0], "x_max": CROP[2], "y_min": CROP[1], "y_max": CROP[3]},
       "landscape": dict(TM["landscape"], actor_origin_unreal_cm=[CE0 * 100.0, -CN1 * 100.0, TM["landscape"]["actor_origin_unreal_cm"][2]],
                         components_x=comps, components_y=comps, vertices_x=nv, vertices_y=nv),
       "origin_elev_m": TM["origin_elev_m"], "spacing_m": 4.0, "vertices_x": nv, "vertices_y": nv, "z_scale": TM["z_scale"],
       "files": {"heightmap_r16": "heightmap_u16.r16", "weightmaps": wms},
       "source": "crop of corridor_82a_sukhna terrain (v2, 2+ km), sector + site 2 levelled to pavement-anchored planes"}
(OUT_T / "terrain_manifest.json").write_text(json.dumps(man, indent=1), encoding="utf-8")

# ------------------------------------------------------------------ sector plan (s = v - V0, 0..400)
rng = random.Random(SEED)
ROAD_Z = 0.05; FOOT_H = 0.15; VER_H = 0.30
roads, foot, parking = [], [], []          # rects in (u0, s0, u1, s1)
def R(lst, u0, s0, u1, s1): lst.append((min(u0, u1), min(s0, s1), max(u0, u1), max(s0, s1)))

R(roads, -192, 6, 192, 13)                 # service road along the highway
R(roads, -5, 0, 5, 400)                    # spine (entrance road continues)
for s0 in (106, 150, 217, 284, 351):       # internal roads
    R(roads, -192, s0, 192, s0 + 7)
for uu in (-192, 185):                     # side roads (loops)
    R(roads, uu, 6, uu + 7, 358)
R(parking, -170, 16, -10, 40); R(parking, 10, 16, 170, 40)      # market parking A (in front of row A)
R(parking, -170, 82, -10, 106); R(parking, 10, 82, 170, 106)    # market parking B
R(foot, -185, 13, 185, 16)                                     # footpath behind service road
for s0 in (106, 150, 217, 284, 351):
    R(foot, -185, s0 - 2.5, -5, s0); R(foot, 5, s0 - 2.5, 185, s0)
    R(foot, -185, s0 + 7, -5, s0 + 9.5); R(foot, 5, s0 + 7, 185, s0 + 9.5)
for (a_, b_) in ((16, 24), (32, 86), (96, 106)):               # v2: openings at s 24-32 / 86-96 = parking entries from the spine
    R(foot, -10, a_, -5, b_); R(foot, 5, a_, 10, b_)
ROWS = [  # variant, s_front, facing (-1 = faces highway/-s, +1 = faces +s), depth
    ("coaching_market", 43.0, -1, 14.0),
    ("electronics_market", 79.0, +1, 14.0),
]
VERANDAH = [(-170, 40, -10, 43), (10, 40, 170, 43), (-170, 79, -10, 82), (10, 79, 170, 82)]


def raster_union(rects, exclude=()):
    """non-overlapping row strips (1 m) of the union of rects, minus exclude rects."""
    cells = set()
    for (u0, s0, u1, s1) in rects:
        for gu in range(int(math.floor(u0)), int(math.ceil(u1))):
            for gs in range(int(math.floor(s0)), int(math.ceil(s1))):
                cells.add((gu, gs))
    for (u0, s0, u1, s1) in exclude:
        for gu in range(int(math.floor(u0)), int(math.ceil(u1))):
            for gs in range(int(math.floor(s0)), int(math.ceil(s1))):
                cells.discard((gu, gs))
    out = []
    for gs in sorted({c[1] for c in cells}):
        us = sorted(c[0] for c in cells if c[1] == gs); start = prev = us[0]
        for x in us[1:] + [None]:
            if x is not None and x == prev + 1:
                prev = x; continue
            out.append((start, gs, prev + 1, gs + 1)); start = prev = x
    # merge identical strips on consecutive rows
    out.sort(key=lambda r: (r[0], r[2], r[1])); merged = []
    for r in out:
        if merged and merged[-1][0] == r[0] and merged[-1][2] == r[2] and merged[-1][3] == r[1]:
            merged[-1] = (r[0], merged[-1][1], r[2], r[3])
        else:
            merged.append(r)
    return merged


road_strips = raster_union(roads + parking)
foot_strips = raster_union(foot, exclude=roads + parking)


def quad_enu(r, dz):
    u0, s0, u1, s1 = r
    pts = []
    for (u, s) in ((u0, s0), (u1, s0), (u1, s1), (u0, s1)):
        e, nn = enu(u, s + V0); pts.append([round(e, 3), round(nn, 3), round(plane(u, s + V0) + dz, 3)])
    return pts


# market rows -> bays
BAY = 6.0; G_H = 4.0; U_H = 3.4
yaw_unreal = {}
for facing in (-1, 1):
    # module front faces local -Y. world front direction (ENU) = facing * V ; Unreal dir = (e, -n)
    dx, dy = facing * V[0], -facing * V[1]
    yaw_unreal[facing] = math.degrees(math.atan2(dx, -dy))
SIGN_N = 8; SHUTTER_N = 8
bays = []; row_boxes = []
for variant, s_front, facing, depth in ROWS:
    for (ua, ub) in ((-170.0, -10.0), (10.0, 170.0)):
        nb = int((ub - ua) // BAY); u_start = ua + ((ub - ua) - nb * BAY) / 2
        floors_row = []
        for k in range(nb):
            uc = u_start + (k + 0.5) * BAY
            if variant == "coaching_market":
                floors = 3; g = "Ground_Shutter" if rng.random() < 0.6 else "Ground_Glass"
                ups = ["Upper_Window", "Upper_Strip" if rng.random() < 0.5 else "Upper_Window"]
                sign = "Sign_Big"
            else:
                floors = 2 if rng.random() < 0.7 else 3; g = "Ground_Glass" if rng.random() < 0.7 else "Ground_Shutter"
                ups = ["Upper_Strip"] + (["Upper_Blank" if rng.random() < 0.5 else "Upper_Window"] if floors == 3 else [])
                sign = "Sign_Band"
            # group bays in pairs so the skyline steps like a real SCO row
            if k % 2 == 1 and floors_row:
                floors = floors_row[-1]["floors"]; ups = ups[:floors - 1] + ["Upper_Window"] * max(0, floors - 1 - len(ups))
            ups = ups[:floors - 1]
            # front-centre of the bay at plinth level (level building: highest plane z under the footprint + verandah)
            sb = s_front if facing < 0 else s_front - depth
            zc = max(plane(uc + du, sb + ds + V0) for du in (-3, 3) for ds in (0, depth))
            e, nn = enu(uc, s_front + V0 if facing < 0 else s_front + V0)
            b = {"variant": variant, "u": round(uc, 2), "s_front": s_front, "facing": facing,
                 "front_enu": [round(e, 3), round(nn, 3)], "z": round(zc + VER_H, 3), "yaw_unreal_deg": round(yaw_unreal[facing], 3),
                 "floors": floors, "modules": [g] + ups, "roof": "Roof_Parapet",
                 "sign": sign, "sign_idx": rng.randrange(SIGN_N), "shutter_idx": rng.randrange(SHUTTER_N),
                 "stair": (k % 5 == 2), "tank": rng.random() < 0.5,
                 "end_left": k == 0, "end_right": k == nb - 1}
            bays.append(b); floors_row.append(b)
        # simple collision box per row half (body behind the 3 m verandah)
        s_body0 = s_front + 3.0 if facing < 0 else s_front - depth
        s_body1 = s_front + depth if facing < 0 else s_front - 3.0
        hmax = max(bb["floors"] for bb in floors_row) * U_H + (G_H - U_H) + 1.0
        uc = (u_start + u_start + nb * BAY) / 2; sc = (s_body0 + s_body1) / 2
        e, nn = enu(uc, sc + V0); zb = min(plane(uc + du, sc + V0 + ds) for du in (-80, 80) for ds in (-6, 6)) - 0.5
        row_boxes.append({"center_enu": [round(e, 3), round(nn, 3)], "z0": round(zb, 3), "size": [round(nb * BAY, 2), round(s_body1 - s_body0, 2), round(hmax + 1.0, 2)],
                          "yaw_unreal_deg": round(yaw_unreal[facing], 3), "label": "%s_%d" % (variant, int(ua))})

# houses: plots 15 x 30 facing their road
houses = []
for (road_s, side) in ((157, +1), (217, -1), (224, +1), (284, -1), (291, +1), (351, -1), (358, +1)):
    for (ua, ub) in ((-185.0, -5.0), (5.0, 185.0)):
        for k in range(int((ub - ua) // 15)):
            uc = ua + (k + 0.5) * 15.0
            plot_front = road_s + (0 if side > 0 else 0)            # road edge
            s_front = road_s + 2.5 * side if True else road_s        # beyond the footpath
            facing = -side                                           # house front faces its road
            depth_dir = side
            s_house_front = s_front + 5.0 * side                     # 5 m front setback
            z = max(plane(uc + du, s_house_front + V0 + dd * depth_dir) for du in (-6, 6) for dd in (0, 14)) + 0.15
            e, nn = enu(uc, s_house_front + V0); ew, nw = enu(uc, s_front + V0)
            houses.append({"front_enu": [round(e, 3), round(nn, 3)], "wall_enu": [round(ew, 3), round(nw, 3)],
                           "z": round(z, 3), "zw": round(plane(uc, s_front + V0) + 0.02, 3),
                           "yaw_unreal_deg": round(yaw_unreal[facing], 3), "type": "House_G1" if rng.random() < 0.6 else "House_G2",
                           "wall_mat_idx": rng.randrange(6)})

# green belt (s 116..148) + verge trees (s 0..6) + avenue trees along the spine
trees = []
for s in range(120, 146, 9):
    for u in range(-180, 181, 12):
        if abs(u) < 12: continue
        uu = u + rng.uniform(-3, 3); ss = s + rng.uniform(-2, 2); e, nn = enu(uu, ss + V0)
        trees.append({"enu": [round(e, 2), round(nn, 2)], "z": round(plane(uu, ss + V0), 3), "yaw": rng.uniform(0, 360), "scale": rng.uniform(0.85, 1.2), "kind": rng.randrange(2)})
for u in range(-185, 186, 14):
    if abs(u) < 10: continue
    e, nn = enu(u, V0 + 3); trees.append({"enu": [round(e, 2), round(nn, 2)], "z": round(zt(e, nn), 3), "yaw": rng.uniform(0, 360), "scale": 1.0, "kind": 1})
lamps = []
for s in range(20, 400, 30):
    if any(r0 - 4 <= s <= r0 + 11 for r0 in (6, 106, 150, 217, 284, 351)):
        continue                                       # v2 fix: no lamp posts inside road crossings (blocked the U-turn at s=110)
    for side in (-1, 1):
        e, nn = enu(side * 7.5, s + V0); lamps.append({"enu": [round(e, 2), round(nn, 2)], "z": round(plane(side * 7.5, s + V0) + FOOT_H, 3),
                                                        "yaw_unreal_deg": round(yaw_unreal[1] + (90 if side < 0 else -90), 2)})

# ------------------------------------------------------------------ entrance ramp (highway -> sector), v from -2 to V0+16
ENT_W = 10.0; ent = []
vs = [x * 1.0 for x in range(-2, int(V0) + 17)]
prof = []
for v in vs:
    zs = []
    for du in (-ENT_W / 2, -2.5, 0, 2.5, ENT_W / 2):
        e, nn = enu(du, v); c = col_z(e, nn); zs.append(max(c if c is not None else -1e9, zt(e, nn)))
    prof.append(max(zs) + 0.03)
end_z = plane(0, V0 + 16) + ROAD_Z
prof[-1] = end_z
for _ in range(60):   # limit grade to 6 % (car-friendly ramp over the kerb), never below the envelope
    for i in range(1, len(prof)): prof[i] = max(prof[i], prof[i - 1] - 0.06)
    for i in range(len(prof) - 2, -1, -1): prof[i] = max(prof[i], prof[i + 1] - 0.06)
for v, z in zip(vs, prof):
    l = enu(-ENT_W / 2, v); r = enu(ENT_W / 2, v)
    ent.append({"l": [round(l[0], 3), round(l[1], 3)], "r": [round(r[0], 3), round(r[1], 3)], "z": round(z, 3)})
step_at_end = abs(prof[-1] - end_z)

# ------------------------------------------------------------------ player starts on Purv Marg (sector side carriageway)
route = json.loads((W / "m35/m35_reverse_route.json").read_text())["waypoints_enu_xyz"]
dense = []
for a, b in zip(route, route[1:]):
    nseg = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 2))
    dense += [(a[0] + (b[0] - a[0]) * k / nseg, a[1] + (b[1] - a[1]) * k / nseg) for k in range(nseg)]
def _in_tris(tris, e, nn):
    for (x1, y1, z1), (x2, y2, z2), (x3, y3, z3) in tris:
        if e < min(x1, x2, x3) or e > max(x1, x2, x3) or nn < min(y1, y2, y3) or nn > max(y1, y2, y3):
            continue
        den = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3)
        if abs(den) < 1e-9: continue
        l1 = ((y2 - y3) * (e - x3) + (x3 - x2) * (nn - y3)) / den; l2 = ((y3 - y1) * (e - x3) + (x1 - x3) * (nn - y3)) / den
        if l1 >= -1e-3 and l2 >= -1e-3 and 1 - l1 - l2 >= -1e-3:
            return l1 * z1 + l2 * z2 + (1 - l1 - l2) * z3
    return None


def start_at(u_target):
    """v2 fix: the route polyline runs along Purv Marg's MEDIAN (hedge + lamp poles). Spawn in the middle of the NE-bound
    carriageway instead: scan across the road from the route point and take the asphalt run on the left of travel
    (left-hand traffic, NE-bound = towards the sector / Tribune Chowk)."""
    ne = list(reversed(dense))
    i = min(range(len(ne)), key=lambda k: abs(uv(*ne[k])[0] - u_target) + 10.0 * (abs(uv(*ne[k])[1]) > 60))
    p, q = ne[max(0, i - 3)], ne[min(len(ne) - 1, i + 3)]
    tx, ty = q[0] - p[0], q[1] - p[1]; tl = math.hypot(tx, ty); tx, ty = tx / tl, ty / tl
    lx, ly = -ty, tx                                   # left of travel
    c = ne[i]
    hits = [d / 4.0 for d in range(-120, 121) if _in_tris(ASPH, c[0] + lx * d / 4.0, c[1] + ly * d / 4.0) is not None]
    runs, cur = [], []
    for d in hits:
        if cur and d - cur[-1] > 0.3:
            runs.append(cur); cur = []
        cur.append(d)
    if cur: runs.append(cur)
    left = [r for r in runs if (r[0] + r[-1]) / 2 > 0.5 and r[-1] - r[0] >= 4.0]
    if not left:
        raise RuntimeError("no NE-bound carriageway found at u=%s (runs %s)" % (u_target, [(r[0], r[-1]) for r in runs]))
    r = min(left, key=lambda r: (r[0] + r[-1]) / 2)
    d = (r[0] + r[-1]) / 2
    e, nn = c[0] + lx * d, c[1] + ly * d
    z = _in_tris(ASPH, e, nn)
    return {"enu": [round(e, 3), round(nn, 3)], "z": round(z, 3), "heading_enu_deg": round(math.degrees(math.atan2(ty, tx)), 2), "u": u_target,
            "lane_offset_from_route_m": round(d, 2), "carriageway_width_m": round(r[-1] - r[0], 2),
            "route_runs_m": [[r2[0], r2[-1]] for r2 in runs]}
starts = {"EXP01_Highway": start_at(-850.0), "EXP01_NearSector": start_at(-150.0)}

# markings: parking bay lines (2.5 m bays, 5 m deep on both long edges) + dashed spine centre line
marks = []
for (u0, s0, u1, s1) in parking:
    k = 0
    while u0 + k * 2.5 <= u1 + 1e-6:
        x = u0 + k * 2.5
        marks.append(quad_enu((x - 0.05, s0, x + 0.05, s0 + 5.0), ROAD_Z + 0.01))
        marks.append(quad_enu((x - 0.05, s1 - 5.0, x + 0.05, s1), ROAD_Z + 0.01)); k += 1
s = 18.0
while s < 398:
    if not any(r0 - 2 <= s <= r0 + 9 for r0 in (6, 106, 150, 217, 284, 351)):
        marks.append(quad_enu((-0.06, s, 0.06, s + 3.0), ROAD_Z + 0.01))
    s += 6.0

layout = {
    "schema": "tricity-exp01-layout-v1", "seed": SEED,
    "frame": {"origin_enu": O, "u": U, "v": V, "V0": V0, "sector_m": SECT, "plane_abc": PL, "plane_fit_max_err_m": round(fit_err, 3), "edge_anchor_max_err_m": round(edge_err, 3), "edge_samples": len(EDGE)},
    "terrain": {"manifest": str((OUT_T / "terrain_manifest.json").relative_to(W)), "crop_enu": CROP, "verts": nv, "components": comps,
                "max_flatten_change_m": round(max_cut, 3)},
    "chunks": {"visual": keep["visual"], "collision": keep["collision"], "foliage": keep["foliage"], "excluded_for_sector": excluded},
    "road_quads": [quad_enu(r, ROAD_Z) for r in road_strips], "marking_quads": marks,
    "foot_boxes": [{"top": quad_enu(r, FOOT_H), "bot": quad_enu(r, -0.10)} for r in foot_strips],
    "verandah_boxes": [{"top": quad_enu(r, VER_H), "bot": quad_enu(r, -0.10)} for r in VERANDAH],
    "entrance": ent, "entrance_end_step_m": round(step_at_end, 3),
    "bays": bays, "row_collision_boxes": row_boxes, "houses": houses, "trees": trees, "lamps": lamps,
    "player_starts": starts,
    "counts": {"road_quads": len(road_strips), "foot_boxes": len(foot_strips), "bays": len(bays), "houses": len(houses),
               "trees": len(trees), "lamps": len(lamps), "chunks_visual": len(keep["visual"]), "chunks_collision": len(keep["collision"]),
               "chunks_excluded": len(excluded)},
}


def sector_box_overlaps():
    """sanity: context buildings (real OBB) inside the sector are skipped; return how many kept in crop."""
    obb = json.loads((W / "m35/m35_buildings_obb.json").read_text())["chunks"]
    kept, skipped = [], 0
    for lst in obb.values():
        for b in lst:
            if not (CROP[0] <= b["cx"] <= CROP[2] and CROP[1] <= b["cy"] <= CROP[3]): continue
            u, v = uv(b["cx"], b["cy"]); r = math.hypot(b["w"], b["d"]) / 2
            if (-200 - r - 5 <= u <= 200 + r + 5 and V0 - r - 5 <= v <= V0 + SECT + r + 5) or \
               (S2["u0"] - r - 5 <= u <= S2["u1"] + r + 5 and S2["v_far"] - r - 5 <= v <= S2["v_edge"] + r):
                skipped += 1; continue
            kept.append(b)
    return kept, skipped


ctx, skipped = sector_box_overlaps()
layout["context_buildings"] = ctx
layout["counts"].update(context_buildings=len(ctx), real_buildings_replaced_by_sector=skipped)
# ------------------------------------------------------------------ site 2: same coaching frontage (reuse test), faces Purv Marg
def q2(u0, v0, u1, v1, dz):
    return [[round(c, 3) for c in enu(u, v)] + [round(plane2(u, v) + dz, 3)] for (u, v) in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))]


s2_front = S2["v_edge"] - 27.0             # parking 22 m + footpath + verandah 3 m in front of the row
s2 = {"plane": PL2, "edge_anchor_max_err_m": round(edge2_err, 3), "bays": [], "row_collision_boxes": [],
      "road_quads": [q2(S2["u0"] + 5, S2["v_edge"] - 24.0, S2["u1"] - 5, S2["v_edge"] - 2.0, ROAD_Z)],
      "foot_boxes": [{"top": q2(S2["u0"] + 5, S2["v_edge"] - 2.0, S2["u1"] - 5, S2["v_edge"] + 0.5, FOOT_H),
                      "bot": q2(S2["u0"] + 5, S2["v_edge"] - 2.0, S2["u1"] - 5, S2["v_edge"] + 0.5, -0.10)}],
      "verandah_boxes": [{"top": q2(S2["u0"] + 5, s2_front, S2["u1"] - 5, s2_front + 3.0, VER_H),
                          "bot": q2(S2["u0"] + 5, s2_front, S2["u1"] - 5, s2_front + 3.0, -0.10)}], "marking_quads": []}
_x = S2["u0"] + 5
while _x <= S2["u1"] - 5 + 1e-6:
    s2["marking_quads"].append(q2(_x - 0.05, S2["v_edge"] - 24.0, _x + 0.05, S2["v_edge"] - 19.0, ROAD_Z + 0.01)); _x += 2.5
_rng2 = random.Random(SEED + 2)
_nb2 = int((S2["u1"] - S2["u0"] - 10) // BAY); _us2 = S2["u0"] + 5 + ((S2["u1"] - S2["u0"] - 10) - _nb2 * BAY) / 2
_yaw2 = yaw_unreal[1]          # faces +v (towards the highway)
for k in range(_nb2):
    uc = _us2 + (k + 0.5) * BAY
    zc = max(plane2(uc + du, s2_front + dd) for du in (-3, 3) for dd in (0, -14))
    e, nn = enu(uc, s2_front + 3.0)
    s2["bays"].append({"variant": "coaching_market", "u": round(uc, 2), "s_front": None, "facing": 1, "front_enu": [round(e, 3), round(nn, 3)],
                       "z": round(zc + VER_H, 3), "yaw_unreal_deg": round(_yaw2, 3), "floors": 3,
                       "modules": ["Ground_Shutter", "Upper_Window", "Upper_Strip"], "roof": "Roof_Parapet", "sign": "Sign_Big",
                       "sign_idx": _rng2.randrange(SIGN_N), "shutter_idx": _rng2.randrange(SHUTTER_N), "stair": k % 5 == 2, "tank": _rng2.random() < 0.5,
                       "end_left": k == 0, "end_right": k == _nb2 - 1, "site": 2})
_uc2 = (_us2 + _us2 + _nb2 * BAY) / 2
_e2, _n2 = enu(_uc2, s2_front + 3.0 - 8.5)
s2["row_collision_boxes"].append({"center_enu": [round(_e2, 3), round(_n2, 3)], "z0": round(min(plane2(_us2, 0), plane2(_us2 + _nb2 * BAY, 0)) - 0.5, 3),
                                  "size": [round(_nb2 * BAY, 2), 11.0, round(G_H + 2 * U_H + 2.0, 2)], "yaw_unreal_deg": round(_yaw2, 3), "label": "site2_coaching"})
layout["site2"] = s2
layout["highway_u_min"] = HW_U[0]
layout["counts"]["site2_bays"] = len(s2["bays"])
(OUT / "exp01_layout_v2.json").write_text(json.dumps(layout), encoding="utf-8")
print(json.dumps({k: layout[k] for k in ("frame", "terrain", "counts")}, indent=1))
print("entrance profile z (every 4 m):", [e["z"] for e in ent[::4]], "end step", round(step_at_end, 3))
print("starts", starts)

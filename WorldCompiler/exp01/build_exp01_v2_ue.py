"""EXP-01 Phase 2/3 builder (UE 5.3.2, UnrealEditor-Cmd -ExecutePythonScript). Builds LV_EXP01_SectorStreaming_Src (v2):
  - same geography/footprints as Phase 1 (layout v2 = v1 sector + parking openings + 2.2 km crop + site 2)
  - SectorKit v2 modules (/Game/Tricity_UT/Shared/SectorKit/Modules2) using the imported Antigravity library (shared MIs only)
  - market: real storefront + upper-floor facade cards between brick piers; atlas signboards (per-instance slot index)
  - pilot (coaching row, ~60 m): AC units, projecting column signs, grime/streak/rust decals, heavier weathering
  - residential: six archetypes, seeded per plot (positions unchanged); EXP01_RES_MODE=pilot -> only the first 14 plots
  - persistent: landscape, highway, sector ground, ALL collision, trees; near detail grouped for the runtime data layer
  - ATricitySectorAnchor per site (data layer + mid/far stages are added by bake_exp01_ue.py / datalayers step)
Env: EXP01_RES_MODE = pilot | all (default all).
"""
import json
import math
import os
import random
import sys
import time
from collections import defaultdict
from pathlib import Path

import unreal

ROOT = Path(r"D:\uegame\amityhorror")
WC = ROOT / "WorldCompiler"
for p in (WC, WC / "exp01", WC / "pg_factory"):
    if str(p) not in sys.path:
        sys.path.insert(0, str(p))
import build_exp01_ue as B1          # noqa: E402  (shared helpers; its main() is not run on import)
import exp01_modules_v2 as M2        # noqa: E402
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402

L = json.loads((WC / "WorldData/EXP01/exp01_layout_v2.json").read_text(encoding="utf-8"))
B1.L = L
B1.O = L["frame"]["origin_enu"]
REPORT = WC / "exp01/EXP01_V2_BUILD_REPORT.json"
RES_MODE = os.environ.get("EXP01_RES_MODE", "all")
KIT = "/Game/Tricity_UT/Shared/SectorKit"
MOD2 = KIT + "/Modules2"
VARDIR = KIT + "/Materials/Variants"
M = 100.0
eal, eas, les, ues = B1.eal, B1.eas, B1.les, B1.ues
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
log, warn, load_first = B1.log, B1.warn, B1.load_first
xf, offset, loc_enu = B1.xf, B1.offset, B1.loc_enu
G_H, U_H, VER = M2.G_H, M2.U_H, M2.VER
SEED = 2201

# ------------------------------------------------------------------ imported library (imported_log written by exp01_import_ue.py)
IMP = {}
for f in Path(r"D:\uegame\TricityAssetExchange\imported_log").glob("*.json"):
    for aid, rec in json.loads(f.read_text(encoding="utf-8"))["assets"].items():
        IMP[aid] = rec["material_instance"]


def lib(aid):
    a = load_first([IMP.get(aid, "")])
    if a is None:
        warn("library MI missing: " + aid)
    return a


def variant_mi(name, parent_aid, tint=None, weather=None, rough=None):
    """child MI of an imported library MI: only parameters change, textures are shared."""
    if not eal.does_directory_exist(VARDIR):
        eal.make_directory(VARDIR)
    path = "%s/%s" % (VARDIR, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = at.create_asset(name, VARDIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", lib(parent_aid))
    if tint is not None:
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    if weather is not None:
        mel.set_material_instance_scalar_parameter_value(mi, "WeatherAmount", weather)
    if rough is not None:
        mel.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", rough)
    eal.save_loaded_asset(mi)
    return mi


V = {}


def build_variants():
    V["brick"] = variant_mi("MIV_Brick_Market", "mat_brick_aged_v01", weather=0.3)
    V["brick_pilot"] = variant_mi("MIV_Brick_MarketPilot", "mat_brick_stained_v01", weather=0.55)
    V["plaster"] = variant_mi("MIV_Plaster_Market", "mat_plaster_cream_v01", weather=0.3)
    V["concrete"] = variant_mi("MIV_Concrete_Frame", "mat_concrete_structural_v01", weather=0.25)
    V["parapet"] = variant_mi("MIV_Concrete_Parapet", "mat_concrete_parapet_aged_v01", weather=0.2)
    V["roof"] = variant_mi("MIV_Roof_Cement", "mat_render_grey_cement_v01")
    V["metal"] = variant_mi("MIV_Metal_Paint", "mat_metal_paint_weathered_v01")
    V["floor"] = lib("mat_pavement_tiles_v01")
    V["foot"] = lib("mat_footpath_concrete_worn_v01")
    V["kerb"] = lib("mat_kerb_painted_chd_v01")
    hw = [("Cream", (1.0, 1.0, 1.0), "mat_plaster_cream_v01"), ("Peach", (1.0, 0.86, 0.74), "mat_plaster_cream_v01"),
          ("Sage", (0.86, 0.95, 0.82), "mat_plaster_offwhite_v01"), ("Butter", (1.0, 0.95, 0.72), "mat_plaster_cream_v01"),
          ("Grey", (0.88, 0.88, 0.9), "mat_render_grey_cement_v01"), ("PaintedBrick", (1.0, 1.0, 1.0), "mat_brick_painted_faded_v01")]
    V["house_walls"] = [variant_mi("MIV_House_%s" % n, aid, tint=t, weather=0.22) for n, t, aid in hw]


def slot_mat2(slot):
    return {"Wall": V["brick"], "Brick": V["brick"], "Frame": V["concrete"], "Parapet": V["parapet"], "Roof": V["roof"],
            "Floor": V["floor"], "Metal": V["metal"], "Gate": V["metal"], "Tank": B1.MAT["Tank"], "Glass": B1.MAT["Glass"],
            "Wood": B1.MAT["Wood"], "Card": lib("fac_shop_glass_electronics_v01"), "SignCard": lib("sgn_tricity_market_atlas_v01"),
            "CutCard": lib("prop_security_grill_v01"), "GateCard": lib("prop_gate_ms_vertical_v01")}.get(slot, V["concrete"])


def build_kit2():
    if not eal.does_directory_exist(MOD2):
        eal.make_directory(MOD2)
    for name, fn in M2.MODULES.items():
        sm, mats = B1.make_mesh(fn(), "%s/SM_SK2_%s" % (MOD2, name), slot_mat2)
        B1.KITMESH[name] = (sm, mats)
    log("SectorKit v2: %d modules in %s" % (len(M2.MODULES), MOD2))


def hism_group2(world, label, folder, groups, collision=False, cull=0, spatial=False, grid=None):
    """groups: key -> (static_mesh, {slot|index: material}, [transforms], [custom float per instance] or None)"""
    holder, root = spawn_hism_container_actor(world, label, folder)
    allx = [t for g in groups.values() for t in g[2]]
    if allx:
        holder.set_actor_location(unreal.Vector(sum(t.translation.x for t in allx) / len(allx), sum(t.translation.y for t in allx) / len(allx),
                                                min(t.translation.z for t in allx)), False, False)
    holder.set_editor_property("is_spatially_loaded", spatial)
    if grid:
        holder.set_editor_property("runtime_grid", grid)
    n = 0
    for i, (key, g) in enumerate(sorted(groups.items(), key=lambda kv: str(kv[0]))):
        sm, overrides, xs = g[0], g[1], g[2]
        custom = g[3] if len(g) > 3 else None
        if not xs or sm is None:
            continue
        cname = "HISM_%d" % i
        n += add_hism_instances(holder, root, cname, sm, xs, enable_collision=collision, cast_shadow=True, start_cull_cm=0, end_cull_cm=cull)
        comp = B1.find_hism(holder, cname)
        if comp is None:
            continue
        mats = B1.KITMESH.get(key[0], (None, []))[1] if isinstance(key[0], str) else []
        for slot, mat in overrides.items():
            if mat is None:
                continue
            if isinstance(slot, int):
                comp.set_material(slot, mat)
            elif slot in mats:
                comp.set_material(mats.index(slot), mat)
        if custom:
            comp.set_num_custom_data_floats(1)
            for k, v in enumerate(custom):
                comp.set_custom_data_value(k, 0, float(v), True)
    return holder, n


# ------------------------------------------------------------------ market
STORE = {"coaching_market": ["fac_shop_coaching_reception_v01", "fac_shop_shutter_closed_v01", "fac_shop_shutter_open_v01",
                             "fac_shop_property_office_v01", "fac_shop_clinic_entrance_v01", "fac_shop_aluminium_entrance_v01"],
         "electronics_market": ["fac_shop_glass_electronics_v01", "fac_shop_narrow_repair_v01", "fac_shop_shutter_open_v01",
                                "fac_shop_shutter_closed_v01", "fac_shop_aluminium_entrance_v01"]}
UPPER = {"coaching_market": ["fac_upper_alu_office_win_v01", "fac_upper_security_grills_v01", "fac_upper_rect_windows_v01",
                             "fac_upper_ac_mount_bay_v01", "fac_upper_metal_sunshade_v01", "fac_upper_tinted_glass_v01"],
         "electronics_market": ["fac_upper_rect_windows_v01", "fac_upper_metal_sunshade_v01", "fac_upper_security_grills_v01",
                                "fac_upper_alu_office_win_v01", "fac_upper_staircase_wall_v01"]}
SIGNS = {"coaching_market": [6, 7, 8, 9, 10, 11, 15, 18, 19, 20, 21, 22, 23, 24],
         "electronics_market": [0, 1, 2, 3, 4, 5, 16, 17, 25, 12, 13, 14]}
COLUMN_SIGNS = ["sgn_diag_tricitylabs_v01", "sgn_bank_tricityfin_v01", "sgn_visa_mapleway_v01", "sgn_hardware_khalsa_v01"]
PILOT_U = (-92.0, -34.0)          # ~58 m of the coaching row (row A, west half)


def is_pilot(b):
    return b["variant"] == "coaching_market" and b.get("site", 1) == 1 and b.get("s_front") == 43.0 and PILOT_U[0] <= b["u"] <= PILOT_U[1]


def build_market(world, bays, label, decals_out):
    groups = {}
    sign_x, sign_idx = [], []
    col = []
    stats = defaultdict(int)

    def add(name, okey, ovr, t):
        k = (name, okey)
        if k not in groups:
            groups[k] = (B1.KITMESH[name][0], ovr, [])
        groups[k][2].append(t)
        stats[name] += 1

    for b in bays:
        e, n = b["front_enu"]; z = b["z"]; yaw = b["yaw_unreal_deg"]; var = b["variant"]
        r = random.Random(SEED * 7919 + int(round(b["u"] * 10)) * 31 + (b.get("site", 1) * 1000003) + (0 if b.get("facing", -1) < 0 else 17))
        pilot = is_pilot(b)
        wall = V["brick_pilot"] if pilot else (V["brick"] if var == "coaching_market" else V["plaster"])
        sf = STORE[var][r.randrange(len(STORE[var]))]
        add("Ground_Bay", (sf, pilot, var), {"Card": lib(sf), "Wall": wall}, xf(e, n, z, yaw))
        floors = b["floors"]
        for i in range(floors - 1):
            up = UPPER[var][r.randrange(len(UPPER[var]))]
            add("Upper_Bay", (up, pilot, var), {"Card": lib(up), "Wall": wall}, xf(e, n, z, yaw, lz=G_H + i * U_H))
        roof_z = G_H + (floors - 1) * U_H
        add("Roof_Parapet", "", {}, xf(e, n, z, yaw, lz=roof_z))
        if b["stair"]:
            add("StairCore", "", {}, xf(e, n, z, yaw, lz=roof_z + 0.2))
        if b["tank"]:
            add("WaterTank", "", {}, xf(e, n, z, yaw, lx=-1.5, ly=4.0, lz=roof_z + 0.2))
        for side, lx in (("end_left", -3.0), ("end_right", 3.0)):
            if b[side]:
                add("EndWall_G", ("", var), {"Wall": wall}, xf(e, n, z, yaw, lx=lx))
                for i in range(floors - 1):
                    add("EndWall_U", ("", var), {"Wall": wall}, xf(e, n, z, yaw, lx=lx, lz=G_H + i * U_H))
        pool = SIGNS[var]
        # storefront fascia board (the blank top band of every Antigravity storefront)
        sign_x.append(xf(e, n, z, yaw, ly=VER + 0.08, lz=2.80, sz=0.78)); sign_idx.append(pool[r.randrange(len(pool))])
        if var == "coaching_market":
            # reference: tall stacked institute boards over the upper floors
            sign_x.append(xf(e, n, z, yaw, ly=-0.22, lz=G_H + 0.35, sx=1.4, sz=1.4)); sign_idx.append(pool[r.randrange(len(pool))])
            if floors >= 3 and (r.random() < 0.55) and not pilot:
                sign_x.append(xf(e, n, z, yaw, ly=-0.22, lz=G_H + U_H + 0.35, sx=1.4, sz=1.4)); sign_idx.append(pool[r.randrange(len(pool))])
        else:
            sign_x.append(xf(e, n, z, yaw, ly=-0.24, lz=G_H - 0.88, sx=1.35, sz=0.8)); sign_idx.append(pool[r.randrange(len(pool))])
        if pilot:
            # AC units on the 2nd-floor piers, projecting column signs, grime + streak + rust decals
            if floors >= 3:
                for lx in (-2.5, 2.5):
                    if r.random() < 0.75:
                        add("AC_Unit", "", {"CutCard": lib("prop_ac_outdoor_unit_v01")}, xf(e, n, z, yaw, lx=lx, ly=0.0, lz=G_H + U_H + 1.0))
            if r.random() < 0.5:
                cs = COLUMN_SIGNS[r.randrange(len(COLUMN_SIGNS))]
                mod = "Sign_Square" if cs in ("sgn_diag_tricitylabs_v01", "sgn_bank_tricityfin_v01") else "Sign_Vertical"
                ox, oy = offset(yaw, -2.78, -0.55)
                add(mod, cs, {"Card": lib(cs)}, unreal.Transform(unreal.Vector(e * M + ox, -n * M + oy, (z + 1.9) * M), unreal.Rotator(0.0, 0.0, yaw + 90.0), unreal.Vector(1, 1, 1)))
            for (lx, ly, lz, dsz, mat) in ((-2.5, VER, 0.6, (1.2, 0.5, 0.6), "mat_decal_lower_wall_grime_v01"),
                                           (2.5, 0.0, G_H + 1.6, (1.2, 0.45, 1.1), "mat_decal_water_streaks_v01"),
                                           (-2.5, 0.0, G_H + U_H + 0.6, (0.6, 0.35, 0.5), "mat_decal_rust_drip_v01")):
                ox, oy = offset(yaw, lx, ly)
                decals_out.append((unreal.Vector(e * M + ox, -n * M + oy, (z + lz) * M), yaw + 90.0, dsz, mat))
        col.append(xf(e, n, z, yaw, lx=-2.775, ly=0.225, lz=(G_H - 0.25) / 2, sx=0.45, sy=0.45, sz=G_H - 0.25))
        if b["end_right"]:
            col.append(xf(e, n, z, yaw, lx=3.0, ly=0.225, lz=(G_H - 0.25) / 2, sx=0.5, sy=0.45, sz=G_H - 0.25))
    holder, _ = hism_group2(world, label + "_Buildings", "EXP01/Near/Market", groups)
    sign_holder, _ = hism_group2(world, label + "_Signs", "EXP01/Near/Market",
                                 {("Sign_Board", "atlas"): (B1.KITMESH["Sign_Board"][0], {"SignCard": lib("sgn_tricity_market_atlas_v01")}, sign_x, sign_idx)})
    stats["signboards"] = len(sign_x)
    return [holder, sign_holder], col, dict(stats)


def spawn_decals(decals, folder):
    out = []
    for (loc, yaw, dsz, mat) in decals:
        mi = lib(mat)
        if mi is None:
            continue
        d = eas.spawn_actor_from_class(unreal.DecalActor, loc, unreal.Rotator(0.0, 0.0, yaw))
        d.set_folder_path(folder)
        dc = d.get_editor_property("decal")
        dc.set_decal_material(mi)
        dc.set_editor_property("decal_size", unreal.Vector(dsz[1] * M, dsz[0] * M, dsz[2] * M))
        d.set_editor_property("is_spatially_loaded", False)
        out.append(d)
    return out


# ------------------------------------------------------------------ residential
ARCH = list(M2.ARCHETYPES.keys())
GATES = ["prop_gate_ms_vertical_v01", "prop_gate_modern_slat_v01", "prop_gate_heritage_arch_v01", "prop_gate_perforated_steel_v01"]
HOUSES_META = []


def build_houses(world, houses):
    groups = {}; col = []; extras = defaultdict(list); stats = defaultdict(int)
    for i, h in enumerate(houses):
        if RES_MODE == "pilot" and i >= 14:
            continue
        r = random.Random(SEED * 104729 + i * 7)
        arch = ARCH[r.randrange(len(ARCH))]
        wi = r.randrange(len(V["house_walls"]))
        wall = V["house_walls"][wi]
        e, n = h["front_enu"]; yaw = h["yaw_unreal_deg"]
        setback = r.uniform(0.0, 1.2)                     # small seeded setback inside the unchanged plot
        groups.setdefault((arch, wi), (B1.KITMESH[arch][0], {"Wall": wall, "CutCard": lib("prop_security_grill_v01")}, []))[2].append(
            xf(e, n, h["z"], yaw, ly=setback))
        style = ("Boundary_Plaster", "Boundary_Brick", "Boundary_Railing")[r.randrange(3)]
        gate = GATES[r.randrange(len(GATES))]
        we, wn = h["wall_enu"]
        groups.setdefault((style, (wi, gate)), (B1.KITMESH[style][0], {"Wall": wall, "Brick": V["brick"], "GateCard": lib(gate)}, []))[2].append(xf(we, wn, h["zw"], yaw))
        floors = M2.ARCHETYPES[arch]["floors"]; top = floors * M2.FH
        if r.random() < 0.7:
            extras["WaterTank"].append(xf(e, n, h["z"], yaw, lx=3.0, ly=setback + 11.2, lz=top + 3.2))
        if r.random() < 0.35:
            extras["SolarHeater"].append(xf(e, n, h["z"], yaw, lx=-3.0, ly=setback + 8.0, lz=top + 0.2))
        if r.random() < 0.6:
            extras["bush"].append(xf(we, wn, h["zw"], yaw + r.uniform(0, 360), lx=r.choice((-5.5, 5.0)), ly=2.2))
        hh = top + 1.2
        col.append(xf(e, n, h["z"], yaw, ly=setback + 7.0, lz=hh / 2, sx=11.0, sy=14.0, sz=hh))
        col.append(xf(we, wn, h["zw"], yaw, lx=-5.0, ly=0.115, lz=0.65, sx=5.0, sy=0.23, sz=1.3))
        col.append(xf(we, wn, h["zw"], yaw, lx=4.5, ly=0.115, lz=0.65, sx=6.0, sy=0.23, sz=1.3))
        stats[arch] += 1
        HOUSES_META.append({"i": i, "front_enu": [e, n], "z": h["z"], "yaw": yaw, "arch": arch, "wall_idx": wi, "setback": round(setback, 3),
                            "floors": floors, "height_m": round(top + 1.1, 2)})
    for k in ("WaterTank", "SolarHeater"):
        if extras[k]:
            groups[(k, "")] = (B1.KITMESH[k][0], {}, extras[k])
    bush = load_first(["/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01"])
    if bush and extras["bush"]:
        groups[("bush", "")] = (bush, {}, extras["bush"])
    holder, _ = hism_group2(world, "EXP01_Houses_v2", "EXP01/Near/Residential", groups)
    return [holder], col, dict(stats)


def pick_tree():
    """prefer the project's broadleaf beech (non-Nanite, has LODs) for Chandigarh avenue/green-belt trees."""
    cands = ["/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Field_01", "/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_02",
             "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01"]
    out = []
    for c in cands:
        sm = load_first([c])
        if sm is None:
            continue
        try:
            nanite = sm.get_editor_property("nanite_settings").get_editor_property("enabled")
        except Exception:
            nanite = None
        lods = B1.ses.get_lod_count(sm)
        tris = sm.get_num_triangles(0)
        log("tree candidate %s nanite=%s lods=%d lod0_tris=%d" % (c.rsplit("/", 1)[1], nanite, lods, tris))
        if (nanite is False or nanite is None) and lods >= 2 and tris < 400000:
            out.append(sm)
    return out or [load_first([cands[-1]])]


# ------------------------------------------------------------------ highway road meshes with road-aligned UVs
ALIGN_LAYERS = {"asphalt", "bridge_deck", "marking", "kerb", "pavement", "median_kerb", "median_cap", "footpath", "cycleway"}


def road_dir_index():
    """nearest corridor road centreline direction (ENU radians) for any point: bucketed segments from the radar road set."""
    roads = json.loads((WC / "WorldData/Compiled/corridor_82a_sukhna_radar/roads.json").read_text(encoding="utf-8"))["roads"]
    segs, grid = [], defaultdict(list)
    for r in roads:
        pts = r["points"]
        for a, b in zip(pts, pts[1:]):
            if math.hypot(b[0] - a[0], b[1] - a[1]) < 0.5:
                continue
            k = len(segs)
            segs.append((a[0], a[1], b[0], b[1]))
            for gx in range(int(math.floor(min(a[0], b[0]) / 40)) - 1, int(math.floor(max(a[0], b[0]) / 40)) + 2):
                for gy in range(int(math.floor(min(a[1], b[1]) / 40)) - 1, int(math.floor(max(a[1], b[1]) / 40)) + 2):
                    grid[(gx, gy)].append(k)

    def at(e, n):
        best, bd = None, 30.0
        for k in grid.get((int(math.floor(e / 40)), int(math.floor(n / 40))), ()):
            x1, y1, x2, y2 = segs[k]
            dx, dy = x2 - x1, y2 - y1
            L2 = dx * dx + dy * dy
            t = max(0.0, min(1.0, ((e - x1) * dx + (n - y1) * dy) / L2))
            d = math.hypot(e - (x1 + t * dx), n - (y1 + t * dy))
            if d < bd:
                bd, best = d, math.atan2(dy, dx)
        return best
    return at


def build_aligned_chunk(cj, path, road_mats, dir_at, FR):
    """same geometry/LODs/materials as the FreeRoam chunk, but UVs rotated per triangle to the nearest road direction, so the
    asphalt grain, kerb stripes and paver joints follow the road instead of world X/Y (FreeRoam assets are not modified)."""
    ox, oy = cj["meta"]["origin_enu_m"]
    layers = cj["layers"]
    used = [ln for ln in FR.VISUAL_LAYER_ORDER if layers.get(ln) and layers[ln].get("t")]
    if not used:
        return None, 0
    count = {"aligned": 0}

    def mesh_for(names, tally):
        dmx = unreal.DynamicMesh()
        for lname in names:
            ld = layers[lname]
            lox, loy = ld.get("origin", [ox, oy])
            dxo, dyo = float(lox) - ox, float(loy) - oy
            V, UV, T = [], [], []
            for t in ld["t"]:
                P = [ld["v"][k] for k in t]
                ce = sum(q[0] for q in P) / 3 + lox
                cn = sum(q[1] for q in P) / 3 + loy
                ang = dir_at(ce, cn) if lname in ALIGN_LAYERS else None
                if ang is not None and tally:
                    count["aligned"] += 1
                ca, sa = (math.cos(ang), math.sin(ang)) if ang is not None else (1.0, 0.0)
                i0 = len(V)
                for q in P:
                    we, wn = q[0] + lox, q[1] + loy
                    al = we * ca + wn * sa
                    ac = -we * sa + wn * ca
                    V.append(unreal.Vector((q[0] + dxo) * M, -(q[1] + dyo) * M, q[2] * M))
                    UV.append(unreal.Vector2D(al / 4.0, -ac / 4.0))
                T.append(unreal.IntVector(i0, i0 + 1, i0 + 2))
            buf = unreal.GeometryScriptSimpleMeshBuffers()
            buf.vertices = V
            buf.uv0 = UV
            buf.triangles = T
            tmp = unreal.DynamicMesh()
            unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(tmp, buf)
            unreal.GeometryScript_Materials.enable_material_i_ds(tmp)
            mid = used.index(lname)
            if mid > 0:
                unreal.GeometryScript_Materials.remap_material_i_ds(tmp, 0, mid)
            unreal.GeometryScript_MeshEdits.append_mesh(dmx, tmp, unreal.Transform())
        return dmx

    lods = [mesh_for(used, True)]
    for subset in (FR.LOD1_LAYERS, FR.LOD2_LAYERS):
        names = [ln for ln in used if ln in subset]
        if names:
            lods.append(mesh_for(names, False))
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", False)
    sm = None
    if len(lods) > 1:
        try:
            res = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh_lo_ds(lods, path, opts)
            sm = res[0] if isinstance(res, (tuple, list)) else res
            if sm is not None:
                B1.ses.set_lod_screen_sizes(sm, FR.CHOSEN_LOD_SCREENS[:len(lods)])
        except Exception as exc:
            warn("multi-LOD road chunk failed (%s), single LOD" % exc)
            sm = None
    if sm is None:
        res = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(lods[0], path, opts)
        sm = res[0] if isinstance(res, (tuple, list)) else res
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=road_mats[ln], material_slot_name=unreal.Name(ln)) for ln in used])
    for sidx in range(len(used)):
        B1.ses.enable_section_collision(sm, False, 0, sidx)
    eal.save_loaded_asset(sm)
    return sm, count["aligned"]


def align_highway(world):
    if str(WC / "m35") not in sys.path:
        sys.path.insert(0, str(WC / "m35"))
    import build_freeroam_ue as FR
    rm = {k: load_first(v) for k, v in {
        "asphalt": [B1.ENV + "/MI_Env_Asphalt"], "marking": [B1.ENV + "/MI_Env_RoadMarking"], "kerb": [B1.ENV + "/MI_Env_Kerb"],
        "kerb_bw": [B1.SUK + "/MI_Realism_Kerb_BW", B1.ENV + "/MI_Env_Kerb"], "pave": [B1.ENV + "/MI_Env_Pavement"],
        "foot": [B1.ENV + "/MI_Env_Footpath"], "soil": [B1.ENV + "/MI_Env_Soil"]}.items()}
    road_mats = {"asphalt": rm["asphalt"], "bridge_deck": rm["asphalt"], "marking": rm["marking"], "kerb": rm["kerb"], "pavement": rm["pave"],
                 "median_kerb": rm["kerb_bw"], "median_cap": rm["pave"], "footpath": rm["foot"], "cycleway": rm["foot"], "visual_skirt": rm["soil"],
                 "bridge_parapet": rm["kerb"], "bridge_pier": rm["pave"], "retaining_wall": rm["pave"]}
    dir_at = road_dir_index()
    d = B1.SECDIR + "/RoadAligned"
    if not eal.does_directory_exist(d):
        eal.make_directory(d)
    corr = WC / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna/visual_chunks"
    n = tri = 0
    for a in list(eas.get_all_level_actors()):
        lab = a.get_actor_label()
        if not lab.startswith("EXP01_RoadVis_"):
            continue
        cid = lab[len("EXP01_RoadVis_"):]
        cj = json.loads((corr / (cid + ".json")).read_text(encoding="utf-8"))
        sm, k = build_aligned_chunk(cj, "%s/SM_EXP01RoadVis_%s" % (d, cid), road_mats, dir_at, FR)
        if sm is not None:
            a.static_mesh_component.set_static_mesh(sm)
            n += 1
            tri += k
    log("highway: %d road chunks rebuilt with road-aligned UVs (%d triangles aligned to the nearest road direction)" % (n, tri))
    return {"aligned_chunks": n, "aligned_triangles": tri}


# ------------------------------------------------------------------ main
def main():
    t0 = time.time()
    build_variants()
    build_kit2()
    if eal.does_asset_exist(B1.MAP_SRC):
        eal.delete_asset(B1.MAP_SRC)
    if not les.new_level_from_template(B1.MAP_SRC, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed creating " + B1.MAP_SRC)
    for a in list(eas.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            eas.destroy_actor(a)
        else:
            try:
                a.set_editor_property("is_spatially_loaded", False)
            except Exception:
                pass
            if isinstance(a, unreal.DirectionalLight):
                a.set_actor_rotation(unreal.Rotator(0.0, -42.0, -110.0), False)
                a.light_component.set_editor_property("intensity", 10.5)
    world = ues.get_editor_world()
    # balanced daylight: real-time sky light + bounded exposure + a little Lumen sky leaking so covered verandahs are not pitch black
    lighting = {}
    sky = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.SkyLight)]
    sky = sky[0] if sky else eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 0))
    slc = sky.get_editor_property("light_component")
    for k, v in (("real_time_capture", True), ("intensity", 1.0), ("mobility", unreal.ComponentMobility.MOVABLE)):
        try:
            slc.set_editor_property(k, v); lighting["sky_" + k] = str(v)
        except Exception as exc:
            warn("skylight %s: %s" % (k, exc))
    ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
    ppv.set_actor_label("EXP01_Daylight_PPV"); ppv.set_folder_path("EXP01/Lighting")
    ppv.set_editor_property("is_spatially_loaded", False); sky.set_editor_property("is_spatially_loaded", False)
    ppv.set_editor_property("unbound", True)
    ps = ppv.get_editor_property("settings")
    for k, v in (("override_auto_exposure_min_brightness", True), ("auto_exposure_min_brightness", 0.6),
                 ("override_auto_exposure_max_brightness", True), ("auto_exposure_max_brightness", 3.0),
                 ("override_auto_exposure_bias", True), ("auto_exposure_bias", 0.3),
                 ("override_lumen_skylight_leaking", True), ("lumen_skylight_leaking", 0.12),
                 ("override_lumen_final_gather_quality", True), ("lumen_final_gather_quality", 1.5)):
        try:
            ps.set_editor_property(k, v); lighting[k] = v
        except Exception as exc:
            warn("ppv %s: %s" % (k, exc))
    ppv.set_editor_property("settings", ps)
    log("lighting: %s" % lighting)
    mi_ls = load_first(["/Game/Tricity_UT/RoadLab/Materials/MI_RoadLabLandscape_4L", B1.ENV + "/MI_TricityLandscape_Master"])
    by = {}
    for ap in eal.list_assets("/Game/Tricity_UT/RoadLab/Materials/Layers", recursive=False):
        a = unreal.load_asset(ap)
        if isinstance(a, unreal.LandscapeLayerInfoObject):
            by[str(a.get_editor_property("layer_name"))] = a
    ls = B1.tlib.import_landscape_from_manifest(world, str(WC / L["terrain"]["manifest"]), mi_ls, [by[n] for n in ("Grass", "Soil", "UrbanGround", "RockShore") if n in by], "EXP01_Landscape", False)
    if not ls:
        raise RuntimeError("landscape import failed")
    ls.set_folder_path("EXP01/Terrain"); ls.set_editor_property("is_spatially_loaded", True); ls.set_editor_property("runtime_grid", "TerrainRoadGrid")
    log("landscape v2: %d verts/side crop %s" % (L["terrain"]["verts"], L["terrain"]["crop_enu"]))

    # footpaths/kerbs/verandah floors with the library materials (sector ground mesh is rebuilt with them)
    B1.MAT["Paver"] = V["foot"]; B1.MAT["Kerb"] = V["kerb"]; B1.MAT["Floor"] = V["floor"]; B1.MAT["Frame"] = V["concrete"]
    ctx = B1.build_context(world)
    ctx["highway_uv_alignment"] = align_highway(world)
    _Uf = L["frame"]["u"]
    B1.ROT_YAW = -math.degrees(math.atan2(_Uf[1], _Uf[0]))     # ground mesh in the sector frame: textures follow the roads
    B1.build_sector_ground(world)
    # site 2 ground: reuse the same builder with the site-2 quads
    s2 = L["site2"]
    saved = {k: L[k] for k in ("road_quads", "foot_boxes", "verandah_boxes", "marking_quads", "entrance")}
    L["road_quads"], L["foot_boxes"], L["verandah_boxes"], L["marking_quads"], L["entrance"] = s2["road_quads"], s2["foot_boxes"], s2["verandah_boxes"], s2["marking_quads"], []
    B1.SECDIR_SAVE = B1.SECDIR
    B1.SECDIR = B1.SECDIR_SAVE + "/Site2"
    if not eal.does_directory_exist(B1.SECDIR):
        eal.make_directory(B1.SECDIR)
    B1.build_sector_ground(world)
    B1.SECDIR = B1.SECDIR_SAVE
    for k, v in saved.items():
        L[k] = v
    for a in eas.get_all_level_actors():
        lab = a.get_actor_label()
        if isinstance(a, unreal.StaticMeshActor) and lab.startswith(("EXP01_SectorGround", "EXP01_SectorMarkings")):
            smp = a.static_mesh_component.get_editor_property("static_mesh")
            if smp is not None and "/Site2/" in smp.get_path_name():
                a.set_actor_label(lab.replace("EXP01_", "EXP01_Site2_"))

    decals = []
    near1, col1, st_m = build_market(world, L["bays"], "EXP01_Market", decals)
    near2, col2, st_s2 = build_market(world, s2["bays"], "EXP01_Site2_Market", [])
    nearh, colh, st_h = build_houses(world, L["houses"])
    dec_actors = spawn_decals(decals, "EXP01/Near/Decals")
    # trees: independent persistent layer (visible from far; LODs handle distance)
    trees = pick_tree()
    tg = {}
    for k, sm in enumerate(trees[:2]):
        hcm = max(1.0, sm.get_bounds().box_extent.z * 2.0); base = 1050.0 / hcm
        xs = [unreal.Transform(loc_enu(t["enu"][0], t["enu"][1], t["z"]), unreal.Rotator(0.0, 0.0, t["yaw"]), unreal.Vector(base * t["scale"], base * t["scale"], base * t["scale"]))
              for t in L["trees"] if t["kind"] % len(trees[:2]) == k]
        tg[("tree%d" % k, "")] = (sm, {}, xs)
    hism_group2(world, "EXP01_Trees", "EXP01/Persistent/Green", tg, cull=300000)
    lamp = load_first(["/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_TwinArmLamp"])
    lamps_h, _ = hism_group2(world, "EXP01_Lamps", "EXP01/Near/Street", {("lamp", ""): (lamp, {}, [xf(p["enu"][0], p["enu"][1], p["z"], p["yaw_unreal_deg"]) for p in L["lamps"]])})
    # persistent simple collision (never streamed: no collision gaps by construction)
    col = col1 + colh
    for rb in L["row_collision_boxes"]:
        e, n = rb["center_enu"]; sx, sy, sz = rb["size"]
        col.append(xf(e, n, rb["z0"], rb["yaw_unreal_deg"], lz=sz / 2, sx=sx, sy=sy, sz=sz))
    for t in L["trees"]:
        col.append(xf(t["enu"][0], t["enu"][1], t["z"], 0.0, lz=2.0, sx=0.45, sy=0.45, sz=4.0))
    for p in L["lamps"]:
        col.append(xf(p["enu"][0], p["enu"][1], p["z"], 0.0, lz=3.0, sx=0.3, sy=0.3, sz=6.0))
    col2b = list(col2)
    for rb in s2["row_collision_boxes"]:
        e, n = rb["center_enu"]; sx, sy, sz = rb["size"]
        col2b.append(xf(e, n, rb["z0"], rb["yaw_unreal_deg"], lz=sz / 2, sx=sx, sy=sy, sz=sz))
    cube = load_first(["/Engine/BasicShapes/Cube"])
    for lab, cl in (("EXP01_SimpleCollision", col), ("EXP01_Site2_SimpleCollision", col2b)):
        h, _ = hism_group2(world, lab, "EXP01/Persistent/Collision", {("cube", ""): (cube, {}, cl)}, collision=True)
        for c in h.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
            c.set_visibility(False, True); c.set_hidden_in_game(True, True); c.set_editor_property("cast_shadow", False)

    # near-detail groups (tagged so the data-layer step can find them after WP conversion)
    near_sets = {"EXP01_TribuneMarket": near1 + nearh + dec_actors + [lamps_h], "EXP01_Site2": near2}
    for sid, acts in near_sets.items():
        for a in acts:
            a.set_editor_property("tags", list(a.get_editor_property("tags")) + [unreal.Name("EXP01Near_" + sid)])
            a.set_editor_property("is_spatially_loaded", False)

    # sector anchors (one per site; reusable: coordinates, footprint, entrance, distances)
    F = L["frame"]; Uv, Vv, V0 = F["u"], F["v"], F["V0"]
    yaw_u = -math.degrees(math.atan2(Uv[1], Uv[0]))
    def enu(u, v): return (B1.O[0] + u * Uv[0] + v * Vv[0], B1.O[1] + u * Uv[1] + v * Vv[1])
    anchors = {}
    for sid, (uc, vc, hu, hv, ent) in {"EXP01_TribuneMarket": (0.0, V0 + 200.0, 205.0, 205.0, (0.0, 0.0)),
                                      "EXP01_Site2": ((L["site2"]["bays"][0]["u"] + L["site2"]["bays"][-1]["u"]) / 2, -74.0, 75.0, 34.0, (-640.0, -30.0))}.items():
        ce, cn = enu(uc, vc)
        zc = B1.L["frame"]["plane_abc"][0]
        an = eas.spawn_actor_from_class(unreal.TricitySectorAnchor, unreal.Vector(ce * M, -cn * M, zc * M), unreal.Rotator(0.0, 0.0, yaw_u))
        an.set_actor_label("EXP01_Anchor_" + sid); an.set_folder_path("EXP01/Persistent/Anchors")
        an.set_editor_property("is_spatially_loaded", False)
        an.set_editor_property("sector_id", sid)
        an.set_editor_property("footprint_half_extent_cm", unreal.Vector2D(hu * M, hv * M))
        ee, en = enu(*ent)
        an.set_editor_property("entrance_location", unreal.Vector(ee * M, -en * M, zc * M))
        anchors[sid] = an

    # player starts, boundary walls, game mode (as Phase 1)
    for tag, s in L["player_starts"].items():
        ps = eas.spawn_actor_from_class(unreal.PlayerStart, loc_enu(s["enu"][0], s["enu"][1], s["z"] + 1.2), unreal.Rotator(0.0, 0.0, -s["heading_enu_deg"]))
        ps.set_actor_label("EXP01_Start_" + tag); ps.set_folder_path("EXP01/Gameplay")
        ps.set_editor_property("is_spatially_loaded", False); ps.set_editor_property("player_start_tag", tag)
    e0, n0, e1, n1 = L["terrain"]["crop_enu"]; e0 += 15; n0 += 15; e1 -= 15; n1 -= 15
    for nm, cx, cy, sx, sy in (("N", (e0 + e1) / 2, n1, e1 - e0, 4.0), ("S", (e0 + e1) / 2, n0, e1 - e0, 4.0),
                               ("E", e1, (n0 + n1) / 2, 4.0, n1 - n0), ("W", e0, (n0 + n1) / 2, 4.0, n1 - n0)):
        w = eas.spawn_actor_from_object(cube, unreal.Vector(cx * M, -cy * M, 100.0 * M), unreal.Rotator())
        w.set_actor_scale3d(unreal.Vector(sx, sy, 400.0)); w.set_actor_label("EXP01_BoundaryWall_" + nm)
        w.set_folder_path("EXP01/Gameplay"); w.set_editor_property("is_spatially_loaded", False)
        w.set_actor_hidden_in_game(True); w.static_mesh_component.set_collision_profile_name("BlockAll")
    gm = unreal.load_asset(B1.MAP_DIR + "/BP_EXP01GameMode")
    world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())
    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    # verification (same traces as Phase 1) on the main sector + site 2 bays
    ver, fails = B1.verify(world)
    s2ok = 0
    for b in s2["bays"]:
        e, n = b["front_enu"]; yaw = b["yaw_unreal_deg"]
        ox, oy = offset(yaw, 0.0, -8.0); ix, iy = offset(yaw, 0.0, 8.0)
        p, _ = B1.trace(world, unreal.Vector(e * M + ox, -n * M + oy, (b["z"] + 6.0) * M), unreal.Vector(e * M + ix, -n * M + iy, (b["z"] + 6.0) * M))
        s2ok += 1 if p is not None else 0
    ver["site2_bay_body"] = [s2ok, len(s2["bays"]) - s2ok]
    out = {"schema": "tricity-exp01-v2-build-v1", "map_src": B1.MAP_SRC, "res_mode": RES_MODE, "kit_v2": sorted(M2.MODULES.keys()),
           "market": st_m, "site2": st_s2, "houses": st_h, "decals": len(dec_actors), "trees": [t.get_name() for t in trees],
           "context": ctx, "houses_meta": HOUSES_META, "wall_variants": [m.get_path_name() for m in V["house_walls"]], "verify_ok_fail": ver, "verify_failures": fails, "warnings": B1.WARN, "log": B1.LOG, "elapsed_s": round(time.time() - t0, 1)}
    REPORT.write_text(json.dumps(out, indent=1), encoding="utf-8")
    log("DONE v2: %s in %.1fs (warnings %d)" % (B1.MAP_SRC, time.time() - t0, len(B1.WARN)))


if __name__ == "__main__":
    if les.is_in_play_in_editor():
        raise RuntimeError("refusing to build during PIE")
    main()

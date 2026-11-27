"""Phase 3A resumable batch builder (UE 5.3 headless editor Python: UnrealEditor-Cmd -ExecutePythonScript).

  env OWS_BATCH = atlas | rep6 | con4 | lodlab | refstreet | pilot_rest | con_rest | context      (one batch per run)
  env OWS_FORCE = 1   rebuild even if the manifest checksum matches

Per asset: geometry/material checksum -> skip if unchanged and the asset exists; ONE mesh asset holds all LODs
(no LODSrc assets), collision/screen sizes set before a single final build; garbage collection every 8 assets.
Writes (Saved/TricityCaptures/OWS_Phase3A/batches/): heartbeat.json (every asset), <batch>_progress.csv, manifest.json,
<batch>_report.json. Never touches assets outside /Game/Tricity_UT/OWS_Phase3A.
"""
import csv
import ctypes
import hashlib
import importlib
import json
import os
import sys
import time

import unreal

os.environ["OWS_LIB"] = "1"
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_phase3a_ue as B  # noqa: E402  (library mode: no main, no quit)
importlib.reload(B)
arch_kit, arch_far = B.arch_kit, B.arch_far

BATCH = os.environ.get("OWS_BATCH", "rep6")
FORCE = os.environ.get("OWS_FORCE") == "1"
SEED = os.environ.get("OWS_SEED") == "1"          # register existing assets (built by the same geometry code) without rebuilding
DEST = os.environ.get("OWS_DEST")                 # optional folder override, e.g. validation builds that must not touch map references
STAGE = os.environ.get("OWS_STAGE") == "1"        # build into Staging/<Pilot|Construction>; production stays untouched until validated
RUN_ID = os.environ.get("OWS_RUN_ID", "manual")
STAGEDIR = "/Game/Tricity_UT/OWS_Phase3A/Staging"
CODE_VERSION = "ows-batch-v1"
OUTDIR = "D:/uegame/amityhorror/Saved/TricityCaptures/OWS_Phase3A/batches"
os.makedirs(OUTDIR, exist_ok=True)
MANIFEST = os.path.join(OUTDIR, "manifest.json")
man = json.load(open(MANIFEST)) if os.path.exists(MANIFEST) else {"assets": {}}
REP = {"batch": BATCH, "run_id": RUN_ID, "pid": os.getpid(), "staged": STAGE, "started_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), "built": 0, "skipped": 0, "errors": [], "retries": 0,
       "assets": []}
T0 = time.time()
GS_AU = getattr(unreal, "GeometryScript_AssetUtils", None)


class PMC(ctypes.Structure):
    _fields_ = [("cb", ctypes.c_ulong), ("PageFaultCount", ctypes.c_ulong), ("PeakWorkingSetSize", ctypes.c_size_t),
                ("WorkingSetSize", ctypes.c_size_t), ("QuotaPeakPagedPoolUsage", ctypes.c_size_t), ("QuotaPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t), ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                ("PagefileUsage", ctypes.c_size_t), ("PeakPagefileUsage", ctypes.c_size_t), ("PrivateUsage", ctypes.c_size_t)]


def mem_mb():
    c = PMC()
    c.cb = ctypes.sizeof(PMC)
    ctypes.windll.psapi.GetProcessMemoryInfo(ctypes.windll.kernel32.GetCurrentProcess(), ctypes.byref(c), c.cb)
    return round(c.WorkingSetSize / 1048576), round(c.PrivateUsage / 1048576)


def heartbeat(**kw):
    ws, pv = mem_mb()
    d = dict(batch=BATCH, utc=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), elapsed_s=round(time.time() - T0, 1), ws_mb=ws, private_mb=pv,
             built=REP["built"], skipped=REP["skipped"], errors=len(REP["errors"]), **kw)
    json.dump(d, open(os.path.join(OUTDIR, "heartbeat.json"), "w"), indent=1)
    unreal.log("[OWSBATCH] " + json.dumps(d))


def geo_hash(geos, mats):
    h = hashlib.sha256(CODE_VERSION.encode())
    for g in geos:
        if isinstance(g, arch_far.AtlasGeo):
            h.update(repr((len(g.V), g.T[:50], [round(x, 3) for v in g.V[:200] for x in v], g.C[:4])).encode())
        else:
            for m in sorted(g.parts):
                V, N, T = g.parts[m]
                h.update(m.encode())
                h.update(repr((len(V), len(T), [round(x, 3) for v in V[:300] for x in v])).encode())
    h.update(repr(mats).encode())
    return h.hexdigest()


def asset_file(path):
    return "D:/uegame/amityhorror/Content/" + path[len("/Game/"):] + ".uasset"


def dyn(g, mats):
    return B.to_dynamic_mesh_atlas(g) if isinstance(g, arch_far.AtlasGeo) else B.to_dynamic_mesh(g, mats)


LAST_SLOTS = []


def check_lod_slots(sm, geos, slots, by_id=True):
    """Read the material slot of every LOD section and correct it if it does not match the geometry's materials
    (the old set_lod_from_static_mesh path left far LODs on slot 0 = Plaster). Sections are ordered by material id."""
    out = []
    if not (hasattr(B.ses, "get_lod_material_slot") and hasattr(B.ses, "set_lod_material_slot")):
        return [{"error": "slot api missing"}]
    for lod, g in enumerate(geos):
        mats = ["FacadeFar"] if isinstance(g, arch_far.AtlasGeo) else B.ordered(g, arch_kit.MATERIALS)
        # copy path: sections follow the remapped material ids; LODSrc import: sections keep the source mesh order (= mats)
        want = sorted(slots.index(m) for m in mats) if (by_id or lod == 0) else [slots.index(m) for m in mats]
        n = sm.get_num_sections(lod)
        if n == 0 and GS_AU is not None:
            # render data for LODs written with deferred PostEditChange is not built yet; read the source LOD instead
            try:
                rl = unreal.GeometryScriptMeshReadLOD()
                rl.set_editor_property("lod_index", lod)
                res = GS_AU.get_section_material_list_from_static_mesh(sm, rl)
                ints = [x for x in (res if isinstance(res, (tuple, list)) else [res]) if isinstance(x, (list, unreal.Array)) and len(x) and isinstance(x[0], int)]
                if ints:
                    n = len(ints[0])
            except Exception as ex:
                out.append({"lod": lod, "error": "section list: %s" % str(ex)[:120]})
                continue
        got = [B.ses.get_lod_material_slot(sm, lod, k) for k in range(n)]
        if got and all(g < 0 for g in got):
            out.append({"lod": lod, "unreadable": "no render data yet (deferred build); verify in the LOD lab"})
            continue
        rec = {"lod": lod, "sections": n, "want": [slots[i] for i in want], "got": [slots[i] if 0 <= i < len(slots) else i for i in got]}
        if n == len(want) and got != want:
            for k in range(n):
                B.ses.set_lod_material_slot(sm, want[k], lod, k)
            rec["fixed"] = True
            rec["after"] = [slots[i] if 0 <= i < len(slots) else i for i in (B.ses.get_lod_material_slot(sm, lod, k) for k in range(n))]
        elif n != len(want):
            rec["count_mismatch"] = True
        out.append(rec)
    return out


def make_lod_mesh(geos, path, matfn, screen, collision=True):
    """One asset, all LODs. LOD0 via create_new_static_mesh_asset_from_mesh; LOD1..n via copy_mesh_to_static_mesh
    (deferred PostEditChange) when available; single final build when screen sizes are applied."""
    slots = []
    for g in geos:
        for m in (["FacadeFar"] if isinstance(g, arch_far.AtlasGeo) else B.ordered(g, arch_kit.MATERIALS)):
            if m not in slots:
                slots.append(m)
    if B.eal.does_asset_exist(path):
        B.eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", collision)
    mats0 = ["FacadeFar"] if isinstance(geos[0], arch_far.AtlasGeo) else B.ordered(geos[0], arch_kit.MATERIALS)
    res = B.GS_NEW.create_new_static_mesh_asset_from_mesh(dyn(geos[0], mats0), path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("create failed " + path)
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=matfn(m), material_slot_name=m) for m in slots])
    mode = "single_asset_deferred"
    if len(geos) > 1:
        # copy_mesh_to_static_mesh (deferred) left LOD1-3 without mesh data in UE 5.3 (verify_03: all LODs rendered as LOD0),
        # so the LODSrc import is the default again; OWS_LODMODE=copy re-enables the copy path for experiments.
        if os.environ.get("OWS_LODMODE") == "copy" and GS_AU is not None and hasattr(GS_AU, "copy_mesh_to_static_mesh"):
            if hasattr(B.ses, "set_lod_count"):          # not exposed in UE 5.3; CopyMeshToStaticMesh grows the LOD list itself
                B.ses.set_lod_count(sm, len(geos))
            for i, g in enumerate(geos[1:], start=1):
                mats = ["FacadeFar"] if isinstance(g, arch_far.AtlasGeo) else B.ordered(g, arch_kit.MATERIALS)
                d = dyn(g, mats)
                # remap section material ids to the asset's slot indices
                for local_idx, name in reversed(list(enumerate(mats))):
                    target = slots.index(name)
                    if target != local_idx:
                        B.GS_M.remap_material_i_ds(d, local_idx, target)
                co = unreal.GeometryScriptCopyMeshToAssetOptions()
                for k, v in (("enable_recompute_normals", False), ("enable_recompute_tangents", True), ("replace_materials", False),
                             ("defer_mesh_post_edit_change", True), ("emit_transaction", False)):
                    try:
                        co.set_editor_property(k, v)
                    except Exception:
                        pass
                lodw = unreal.GeometryScriptMeshWriteLOD()
                lodw.set_editor_property("lod_index", i)
                try:
                    GS_AU.copy_mesh_to_static_mesh(d, sm, co, lodw)
                    if B.ses.get_lod_count(sm) <= i:
                        raise RuntimeError("LOD %d not written (count %d)" % (i, B.ses.get_lod_count(sm)))
                except Exception as ex:                  # per-LOD fallback; check_lod_slots fixes the slot mapping afterwards
                    mode = "mixed_fallback"
                    REP.setdefault("lod_fallbacks", []).append({"path": path, "lod": i, "reason": str(ex)[:200]})
                    src = B.make_mesh(g, path.rsplit("/", 1)[0] + "/LODSrc/" + path.rsplit("/", 1)[1] + "_LOD%dSrc" % i, matfn, collision=False)
                    B.ses.set_lod_from_static_mesh(sm, i, src, 0, True)
        else:
            mode = "fallback_lodsrc"
            for i, g in enumerate(geos[1:], start=1):
                src = B.make_mesh(g, path.rsplit("/", 1)[0] + "/LODSrc/" + path.rsplit("/", 1)[1] + "_LOD%dSrc" % i, matfn, collision=False)
                B.ses.set_lod_from_static_mesh(sm, i, src, 0, True)
    if collision:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    if screen:
        B.ses.set_lod_screen_sizes(sm, screen[:len(geos)])      # one build with everything applied
    global LAST_SLOTS
    LAST_SLOTS = check_lod_slots(sm, geos, slots, by_id=(mode != "fallback_lodsrc"))
    B.eal.save_loaded_asset(sm)
    return sm, mode


def build_one(rec, cls, folder, prefix):
    rec = apply_override(rec)
    aid = rec["id"]
    b = cls(dict(rec))
    geos = [b.build(l) for l in range(4)]
    if rec.get("detail") == "neutral_massing" or geos[0].tris() == 0:
        geos = [geos[0]]
    geos = [g for g in geos if g.tris() > 0]
    if not geos:
        REP["errors"].append({"id": aid, "error": "empty geometry"})
        return
    if STAGE:
        folder = STAGEDIR + ("/Construction" if prefix == "OWSC" else "/Pilot")
    path = "%s/SM_%s_%s" % (DEST or folder, prefix, B.short(aid))
    import ows_hash
    hsh = ows_hash.spec_hash(rec, cls.__name__)
    prev = man["assets"].get(path)
    if SEED and B.eal.does_asset_exist(path):
        f = asset_file(path)
        man["assets"][path] = {"hash": hsh, "id": aid, "seeded_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                               "file_sha256": hashlib.sha256(open(f, "rb").read()).hexdigest() if os.path.exists(f) else None}
        REP["skipped"] += 1
        REP["assets"].append({"id": aid, "path": path, "status": "seeded_existing"})
        json.dump(man, open(MANIFEST, "w"), indent=1)
        return
    if not STAGE and not FORCE and prev and prev.get("hash") == hsh and B.eal.does_asset_exist(path):
        REP["skipped"] += 1
        REP["assets"].append({"id": aid, "path": path, "status": "skipped_unchanged"})
        return
    scr, R = B.screen_sizes(geos[0])
    t = time.time()
    heartbeat(stage="building", asset_id=aid, index=REP["built"] + REP["skipped"] + 1)
    for attempt in (1, 2):
        try:
            sm, mode = make_lod_mesh(geos, path, lambda s, r=rec: B.slot_material(s, r), scr, True)
            break
        except Exception as ex:
            if attempt == 2:
                REP["errors"].append({"id": aid, "error": str(ex)[:300]})
                return
            REP["retries"] += 1
    secs = round(time.time() - t, 2)
    f = asset_file(path)
    size = os.path.getsize(f) if os.path.exists(f) else None
    ws, pv = mem_mb()
    entry = {"id": aid, "path": path, "status": "built", "mode": mode, "seconds": secs, "bytes": size, "tris": [g.tris() for g in geos],
             "screen_sizes": [round(x, 4) for x in scr[:len(geos)]], "lod_slots": LAST_SLOTS, "ws_mb": ws, "private_mb": pv, "hash": hsh,
             "file_sha256": hashlib.sha256(open(f, "rb").read()).hexdigest() if os.path.exists(f) else None}
    if STAGE:   # production manifest entry is written by ows_validate on promotion, not here
        entry["production_path"] = "%s/SM_%s_%s" % (B.CONDIR if prefix == "OWSC" else B.PILOTDIR, prefix, B.short(aid))
        entry["geo_tris"] = [g.tris() for g in geos]
        lm = [["FacadeFar"] if isinstance(g, arch_far.AtlasGeo) else B.ordered(g, arch_kit.MATERIALS) for g in geos]
        entry["lod_material_paths"] = [sorted({B.slot_material(m, rec).get_path_name().split(".")[0] for m in ms}) for ms in lm]
    else:
        man["assets"][path] = {"hash": hsh, "id": aid, "built_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), "file_sha256": entry["file_sha256"]}
    REP["built"] += 1
    REP["assets"].append(entry)
    with open(os.path.join(OUTDIR, "%s_progress.csv" % BATCH), "a", newline="") as fh:
        csv.writer(fh).writerow([BATCH, aid, path, entry["seconds"], size, ws, pv, mode, hsh[:12]])
    json.dump(man, open(MANIFEST, "w"), indent=1)
    if (REP["built"] % 8) == 0:
        unreal.SystemLibrary.collect_garbage()


INTDIR = "/Game/Tricity_UT/OWS_Phase3A/Interiors"
EOW_REG = os.path.join(os.path.dirname(HERE), "design", "EvolvableOpenWorld", "registry")
ONLY_ID = os.environ.get("OWS_ONLY_ID") or None          # upgrade demo: touch exactly one building
EOW_MAP = B.MAPDIR + "/EOW_Lab"
MISDIR = "/Game/Tricity_UT/OWS_Phase3A/Missions"


def apply_override(rec):
    """Manual/approved improvements are override DATA merged at build time (doc 21) - generated files are never hand-edited."""
    p = os.path.join(EOW_REG, "overrides", "%s.json" % rec["id"])
    if os.path.exists(p):
        ov = json.load(open(p, encoding="utf-8-sig"))
        rec = dict(rec, **ov.get("fields", {}))
        REP.setdefault("overrides_applied", {})[rec["id"]] = ov.get("version")
    return rec


def fit_transform(sm, fit, long_mode, x, y, z, yaw):
    """PG_001 rule: bottom-centre of the mesh bounds at (x, y, z) Unreal metres, uniform scale to a real size."""
    import math
    bb = sm.get_bounding_box()
    mn, mx = bb.min, bb.max
    sx, sy, sz = mx.x - mn.x, mx.y - mn.y, mx.z - mn.z
    kind, val = fit
    s = (val * 100.0 / max(sx, sy, 1e-3)) if kind == "len" else (val * 100.0 / max(sz, 1e-3))
    if long_mode == "long_y" and sx > sy:
        yaw += 90.0
    c = ((mn.x + mx.x) / 2 * s, (mn.y + mx.y) / 2 * s, mn.z * s)
    cy, syw = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    rc = (c[0] * cy - c[1] * syw, c[0] * syw + c[1] * cy, c[2])
    loc = unreal.Vector(x * 100.0 - rc[0], y * 100.0 - rc[1], z * 100.0 - rc[2])
    return unreal.Transform(location=loc, rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), scale=unreal.Vector(s, s, s))


def spawn_furniture(pkg_path, folder="Furniture"):
    pkg = json.load(open(pkg_path, encoding="utf-8"))
    batches = {}
    for it in pkg["items"]:
        sm = unreal.load_asset(it["mesh"])
        if sm is None:
            REP["errors"].append({"id": it["mesh"], "error": "furniture mesh missing"})
            continue
        batches.setdefault(it["mesh"], (sm, []))[1].append(fit_transform(sm, it["fit"], it["long_mode"], it["x_m"], it["y_m"], it["z_m"], it["yaw_deg"]))
    inst = B.actors.spawn_actor_from_class(unreal.TricityPropInstancer, unreal.Vector(0, 0, 0))
    out = []
    for path, (sm, ts) in batches.items():
        b = unreal.TricityPropBatch()
        b.set_editor_property("mesh", sm)
        b.set_editor_property("instances", ts)
        b.set_editor_property("collision", True)
        out.append(b)
    inst.set_editor_property("batches", out)
    inst.set_actor_label("FURNITURE_v%d" % pkg["package_version"])
    inst.set_folder_path(folder)
    return {"package": os.path.basename(pkg_path), "items": len(pkg["items"]), "meshes": len(out)}


def build_eow_lab(pil):
    """Isolated upgrade-demo map (doc 27 Area D): one building + its interior streamer + ground + a PlayerStart at its door.
    Mission content is added later by a separate level, never by editing the building."""
    bid = ONLY_ID or pil["enterable"]["attached_pg"]
    rec = next(r for r in pil["buildings"] if r["id"] == bid)
    B.level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if B.eal.does_asset_exist(EOW_MAP):
        B.eal.delete_asset(EOW_MAP)
    if not B.level_sub.new_level_from_template(EOW_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + EOW_MAP)
    B.setup_template_level()
    x, y = rec["centroid_enu"]
    win = (x - 45, y - 45, x + 45, y + 45)
    n_ground = B.place_ground(win, "Ground")
    n_roads = B.place_roads(win, "Roads", ("OWS_Phase3A", "eow_lab"))
    a = "%s/SM_OWS_%s" % (B.PILOTDIR, B.short(bid))
    B.spawn_mesh(a, x, y, 0.0, "EOW_%s" % B.short(bid), "Building", ("OWS_Phase3A", "eow_lab", bid))
    ok = spawn_interior_streamer(rec, "Building")
    c = json.load(open(os.path.join(EOW_REG, "aperture_contracts", bid + ".json"), encoding="utf-8"))
    ex = c["entries"][0]["exit_transform_local"]
    # The lab game mode spawns a car (SportsCar_Pawn); the old start at the door intersected the building (spawn failed,
    # 2026-11-26). Walk outward from the door along the exit normal and take the first point where a car-sized box overlaps nothing.
    import math
    door_e, door_n, yaw_out = x + ex[0], y + ex[1], ex[3]
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    otypes = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2]
    spawn, tried = None, []
    for d in [4.0 + 1.0 * i for i in range(26)]:
        e, n = door_e + d * math.cos(math.radians(yaw_out)), door_n + d * math.sin(math.radians(yaw_out))
        loc = unreal.Vector(e * 100, -n * 100, 150.0)
        hits = unreal.SystemLibrary.box_overlap_actors(world, loc, unreal.Vector(300.0, 300.0, 100.0), otypes, unreal.Actor, []) or []   # UE Python returns None when nothing overlaps
        tried.append([round(d, 1), len(hits)])
        if not hits:
            spawn = (d, loc)
            break
    if spawn is None:
        REP["errors"].append({"id": bid, "error": "no collision-free vehicle start within 30 m of the door", "tried": tried})
        spawn = (tried[-1][0], unreal.Vector((door_e + 30 * math.cos(math.radians(yaw_out))) * 100, -(door_n + 30 * math.sin(math.radians(yaw_out))) * 100, 150.0))
    ps = B.actors.spawn_actor_from_class(unreal.PlayerStart, spawn[1], unreal.Rotator(roll=0, pitch=0, yaw=-(yaw_out + 180.0)))
    ps.set_actor_label("EOW_PlayerStart_vehicle")
    B.level_sub.save_current_level()
    REP["map"] = {"path": EOW_MAP, "building": bid, "ground_tiles": n_ground, "roads": n_roads, "interior_streamer": ok,
                  "player_start": {"distance_from_door_m": spawn[0], "overlap_probe": tried, "facing": "building"}}


def build_mission_level(pil):
    """v4 mission content: its own level (props + light) placed at the building transform by a streamer; building assets untouched."""
    bid = ONLY_ID or pil["enterable"]["attached_pg"]
    rec = next(r for r in pil["buildings"] if r["id"] == bid)
    lvl = "%s/L_MIS_%s_v1" % (MISDIR, B.short(bid))
    B.level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if B.eal.does_asset_exist(lvl):
        B.eal.delete_asset(lvl)
    if not B.level_sub.new_level(lvl):
        raise RuntimeError("new_level failed " + lvl)
    c = json.load(open(os.path.join(EOW_REG, "aperture_contracts", bid + ".json"), encoding="utf-8"))
    ex = c["entries"][0]["exit_transform_local"]
    props = [("/Game/FreeFurniturePack/Meshes/SM_Classic_table", ["len", 1.2], None, 0.0, 0.0), ("/Game/FreeFurniturePack/Meshes/SM_Classic_chair", ["h", 0.95], None, 0.9, 90.0)]
    batches = []
    for mesh, fit, lm, off, yaw in props:          # a "notice desk" outside the entrance (mission marker content)
        sm = unreal.load_asset(mesh)
        t = fit_transform(sm, fit, lm, ex[0] + off, -ex[1] - 1.5, 0.0, yaw)
        b = unreal.TricityPropBatch()
        b.set_editor_property("mesh", sm)
        b.set_editor_property("instances", [t])
        b.set_editor_property("collision", True)
        batches.append(b)
    inst = B.actors.spawn_actor_from_class(unreal.TricityPropInstancer, unreal.Vector(0, 0, 0))
    inst.set_editor_property("batches", batches)
    inst.set_actor_label("MISSION_PROPS_v1")
    L = B.actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(ex[0] * 100, -ex[1] * 100, 300.0))
    L.point_light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    L.point_light_component.set_editor_property("light_color", unreal.Color(r=255, g=60, b=40, a=255))
    B.level_sub.save_current_level()
    # place the mission streamer in the lab map (the map = placement layer; building packages are not touched)
    B.level_sub.load_level(EOW_MAP)
    for a in list(B.actors.get_all_level_actors()):
        if a.get_actor_label().startswith("MISSTREAM_"):
            B.actors.destroy_actor(a)
    x, y = rec["centroid_enu"]
    s = B.actors.spawn_actor_from_class(unreal.TricityBuildingInterior, unreal.Vector(x * 100, -y * 100, 0.0))
    s.set_editor_property("interior_level", unreal.load_asset(lvl))
    s.set_editor_property("load_radius", 6000.0)
    s.set_editor_property("unload_radius", 8000.0)
    s.set_actor_label("MISSTREAM_%s_v1" % B.short(bid))
    B.level_sub.save_current_level()
    REP["mission"] = {"level": lvl, "building": bid, "streamer_in": EOW_MAP}


def build_interior_one(rec):
    """Interior mesh (partitions, upper slabs, stairs, counter) in the building-local frame of the exterior (doc 11)."""
    rec = apply_override(rec)
    aid = rec["id"]
    g = arch_kit.Building(dict(rec)).build_interior()
    if g.tris() == 0:
        REP["errors"].append({"id": aid, "error": "empty interior"})
        return
    folder = (STAGEDIR + "/Interiors") if STAGE else INTDIR
    path = "%s/SM_INT_%s" % (folder, B.short(aid))
    mats = B.ordered(g, arch_kit.MATERIALS)
    t = time.time()
    heartbeat(stage="building_interior", asset_id=aid)
    try:
        make_lod_mesh([g], path, lambda s, r=rec: B.slot_material(s, r), None, True)
    except Exception as ex:
        REP["errors"].append({"id": aid + "/INT", "error": str(ex)[:300]})
        return
    f = asset_file(path)
    entry = {"id": aid + "/INT", "path": path, "status": "built", "kind": "interior", "seconds": round(time.time() - t, 2), "tris": [g.tris()],
             "lod_slots": LAST_SLOTS, "file_sha256": hashlib.sha256(open(f, "rb").read()).hexdigest() if os.path.exists(f) else None}
    if STAGE:
        entry["production_path"] = "%s/SM_INT_%s" % (INTDIR, B.short(aid))
        entry["geo_tris"] = [g.tris()]
        entry["lod_material_paths"] = [sorted({B.slot_material(m, rec).get_path_name().split(".")[0] for m in mats})]
    REP["built"] += 1
    REP["assets"].append(entry)


def build_interior_levels(pil):
    """One level per enterable building: its interior mesh at the origin + its interior lights (lights are interior-owned)."""
    out = []
    by = {r["id"]: r for r in pil["buildings"]}
    for key, bid in pil["enterable"].items():
        if ONLY_ID and bid != ONLY_ID:
            continue
        rec = by[bid]
        mesh = "%s/SM_INT_%s" % (INTDIR, B.short(bid))
        lvl = "%s/L_INT_%s" % (INTDIR, B.short(bid))
        if not B.eal.does_asset_exist(mesh):
            REP["errors"].append({"id": bid, "error": "interior mesh missing (promote first): " + mesh})
            continue
        B.level_sub.load_level("/Engine/Maps/Templates/Template_Default")
        if B.eal.does_asset_exist(lvl):
            B.eal.delete_asset(lvl)
        if not B.level_sub.new_level(lvl):
            REP["errors"].append({"id": bid, "error": "new_level failed " + lvl})
            continue
        a = B.spawn_mesh(mesh, 0.0, 0.0, 0.0, "INT_%s" % B.short(bid), "Interior", ("OWS_Phase3A", "interior", bid))
        # interior lighting package (interior-only upgrade, registry/lighting/<id>_v<n>.json); defaults = the v1 lighting
        lp = {"lumens": 1500.0, "attenuation_radius_cm": 700.0, "temperature_k": None, "package_version": 1}
        lpath = os.environ.get("OWS_INT_LIGHT")
        if lpath and os.path.exists(lpath):
            j = json.load(open(lpath, encoding="utf-8-sig"))
            if j.get("building_id") == bid:
                lp.update({k: j[k] for k in ("lumens", "attenuation_radius_cm", "temperature_k", "package_version") if k in j})
        n = 0
        for (lx, ly, lz) in (rec.get("interior") or {}).get("lights", []):
            L = B.actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(lx * 100, -ly * 100, lz * 100))
            L.set_folder_path("InteriorLights")
            lc = L.point_light_component
            lc.set_mobility(unreal.ComponentMobility.MOVABLE)
            lc.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
            lc.set_editor_property("intensity", float(lp["lumens"]))
            lc.set_editor_property("attenuation_radius", float(lp["attenuation_radius_cm"]))
            lc.set_editor_property("source_length", 120.0)
            if lp["temperature_k"]:
                lc.set_editor_property("use_temperature", True)
                lc.set_editor_property("temperature", float(lp["temperature_k"]))
            n += 1
        furn = None
        fp = os.environ.get("OWS_FURNITURE_PKG")
        if fp and os.path.exists(fp) and json.load(open(fp, encoding="utf-8"))["building_id"] == bid:
            furn = spawn_furniture(fp)            # interior-only upgrade: furniture lives in the interior level
        B.level_sub.save_current_level()
        out.append({"building_id": bid, "level": lvl, "mesh": mesh, "lights": n, "furniture": furn, "lighting": lp})
    REP["interior_levels"] = out


def spawn_interior_streamer(rec, folder):
    """ATricityBuildingInterior at the building transform; loads L_INT_<id> within 45 m, unloads beyond 60 m (doc 14)."""
    lvl = "%s/L_INT_%s" % (INTDIR, B.short(rec["id"]))
    if not B.eal.does_asset_exist(lvl):
        return False
    x, y = rec["centroid_enu"]
    s = B.actors.spawn_actor_from_class(unreal.TricityBuildingInterior, unreal.Vector(x * 100, -y * 100, 0.0))
    s.set_editor_property("interior_level", unreal.load_asset(lvl))
    s.set_editor_property("load_radius", 4500.0)
    s.set_editor_property("unload_radius", 6000.0)
    s.set_actor_label("INTSTREAM_%s" % B.short(rec["id"]))
    s.set_folder_path(folder)
    s.set_editor_property("tags", [unreal.Name(t) for t in ("OWS_Phase3A", "interior_streamer", rec["id"])])
    return True


def spawn_interior_streamer_v3(rec, folder, policy_path, level_path=None):
    """V3 streamer (PG_Streaming_V3 doc 08): versioned policy, occupancy bounds + entrance barrier from the aperture contract.
    Same in-place placement as v1: actor at the building origin, interior level authored in building-local coordinates."""
    lvl = level_path or "%s/L_INT_%s" % (INTDIR, B.short(rec["id"]))
    if not B.eal.does_asset_exist(lvl):
        return None
    import math
    pol = json.load(open(policy_path, encoding="utf-8-sig"))
    c = json.load(open(os.path.join(EOW_REG, "aperture_contracts", rec["id"] + ".json"), encoding="utf-8"))
    x, y = rec["centroid_enu"]
    s = B.actors.spawn_actor_from_class(unreal.TricityBuildingInterior, unreal.Vector(x * 100, -y * 100, 0.0))
    s.set_editor_property("interior_level", unreal.load_asset(lvl))
    s.set_editor_property("building_id", rec["id"])
    s.set_editor_property("use_legacy_radii", False)
    p = s.get_editor_property("policy")
    for k_json, k_ue in (("preloadDistanceCm", "preload_distance_cm"), ("unloadDistanceCm", "unload_distance_cm"), ("unloadDelaySeconds", "unload_delay_seconds"),
                         ("entryRequiresCollisionReady", "entry_requires_collision_ready"), ("retainWhileOccupied", "retain_while_occupied"),
                         ("retainForActiveMission", "retain_for_active_mission"), ("useVelocityPrediction", "use_velocity_prediction"),
                         ("velocityLookaheadSeconds", "velocity_lookahead_seconds"), ("enableWindowProxy", "enable_window_proxy"),
                         ("disableProxyWhenInteriorReady", "disable_proxy_when_interior_ready"), ("loadTimeoutSeconds", "load_timeout_seconds")):
        if k_json in pol:
            p.set_editor_property(k_ue, pol[k_json])
    p.set_editor_property("policy_version", pol.get("schemaVersion", "1.0.0"))
    s.set_editor_property("policy", p)
    # occupancy = union of the usable boundaries of all floors (building-local, Unreal axes: x east, y = -north), up to the roof
    pts = [q for f in c["floors"] for q in f["usable_boundary"]]
    ztop = max(f["z_floor_m"] + f["ftf_m"] for f in c["floors"])
    s.set_editor_property("occupancy_bounds_local", unreal.Box(min=unreal.Vector(min(q[0] for q in pts) * 100, -max(q[1] for q in pts) * 100, -50.0),
                                                              max=unreal.Vector(max(q[0] for q in pts) * 100, -min(q[1] for q in pts) * 100, ztop * 100 + 50.0)))
    # entrance barrier: a thin box just inside the main entry (closed until the interior is Ready)
    ex, ey, ez, eyaw = c["entries"][0]["entry_transform_local"]
    s.set_editor_property("entrance_barrier_local", unreal.Transform(location=unreal.Vector(ex * 100, -ey * 100, ez * 100 + 110.0),
                                                                     rotation=unreal.Rotator(roll=0, pitch=0, yaw=-eyaw)))
    s.set_editor_property("entrance_barrier_extent", unreal.Vector(10.0, 70.0, 110.0))
    s.set_actor_label("INTSTREAM_V3_%s" % B.short(rec["id"]))
    s.set_folder_path(folder)
    s.set_editor_property("tags", [unreal.Name(t) for t in ("interior_streamer", "v3", rec["id"])])
    return s


def patch_pilot_interiors(pil):
    """Pilot map: drop the baked-in interior lights (now inside the interior levels) and add one streamer per enterable building."""
    B.level_sub.load_level(B.PILOT_MAP)
    removed = 0
    for a in list(B.actors.get_all_level_actors()):
        if str(a.get_folder_path()) == "Pilot/InteriorLights" or a.get_actor_label().startswith("INTSTREAM_"):
            B.actors.destroy_actor(a)
            removed += 1
    by = {r["id"]: r for r in pil["buildings"]}
    added = sum(1 for bid in pil["enterable"].values() if spawn_interior_streamer(by[bid], "Pilot/InteriorStreamers"))
    B.level_sub.save_current_level()
    REP["pilot_patch"] = {"map": B.PILOT_MAP, "removed_lights_or_old_streamers": removed, "streamers_added": added}


HLODDIR = "/Game/Tricity_UT/OWS_Phase3A/HLOD"
HLOD_SRC_MAP = B.MAPDIR + "/EOW_HLODLab"           # non-WP source; converted to EOW_HLODLab_WP by the engine's convert commandlet
HLOD_WINDOW_M = 150.0


def apply_hlod_package(pkg_path):
    """Versioned HLOD representation (registry/hlod/<lab>_v<n>.json): create/update the HLOD layer assets only (V5)."""
    pkg = json.load(open(pkg_path, encoding="utf-8-sig"))
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    layers = {}
    for spec in sorted(pkg["layers"], key=lambda s: 0 if not s.get("parent") else 1):   # parents first
        path = "%s/%s" % (HLODDIR, spec["name"])
        L = unreal.load_asset(path) if B.eal.does_asset_exist(path) else tools.create_asset(spec["name"], HLODDIR, unreal.HLODLayer, None)
        layers[spec["name"]] = L
    for spec in pkg["layers"]:
        L = layers[spec["name"]]
        L.set_editor_property("layer_type", getattr(unreal.HLODLayerType, spec["type"]))
        L.set_editor_property("is_spatially_loaded", True)
        L.set_editor_property("cell_size", int(spec["cell_m"] * 100))
        L.set_editor_property("loading_range", float(spec["loading_range_m"] * 100))
        if spec.get("parent"):
            L.set_editor_property("parent_layer", layers.get(spec["parent"]) or unreal.load_asset("%s/%s" % (HLODDIR, spec["parent"])))
        st = L.get_editor_property("hlod_builder_settings")
        for k, v in (spec.get("settings") or {}).items():          # e.g. {"mesh_approximation_settings.approximation_accuracy": 1.0}
            obj, parts = st, k.split(".")
            chain = [obj]
            for part in parts[:-1]:
                chain.append(chain[-1].get_editor_property(part))
            chain[-1].set_editor_property(parts[-1], v)
            for i in range(len(parts) - 2, -1, -1):                 # write structs back up the chain
                chain[i].set_editor_property(parts[i], chain[i + 1])
        B.eal.save_loaded_asset(L)
    REP["hlod_package"] = {"file": os.path.basename(pkg_path), "version": pkg["package_version"], "layers": sorted(layers)}
    return pkg, layers


def build_hlod_lab(pil):
    """V5 lab source map: the PG + existing neighbour assets (no rebuild) within +-150 m, ground, roads, interior streamer, vehicle start.
    Buildings get the HLOD layer named by the HLOD package; ground/roads/streamer/start are not HLOD sources."""
    pkg, layers = apply_hlod_package(os.environ["OWS_HLOD_PKG"])
    bid = ONLY_ID or pil["enterable"]["attached_pg"]
    rec = next(r for r in pil["buildings"] if r["id"] == bid)
    cx, cy = rec["centroid_enu"]
    win = (cx - HLOD_WINDOW_M, cy - HLOD_WINDOW_M, cx + HLOD_WINDOW_M, cy + HLOD_WINDOW_M)
    B.level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if B.eal.does_asset_exist(HLOD_SRC_MAP):
        B.eal.delete_asset(HLOD_SRC_MAP)
    if not B.level_sub.new_level_from_template(HLOD_SRC_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + HLOD_SRC_MAP)
    B.setup_template_level()
    n_ground = B.place_ground(win, "Ground")
    n_roads = B.place_roads(win, "Roads", ("OWS_Phase3A", "eow_hlodlab"))
    # V5 run 1 finding: the convert commandlet puts actors without an HLOD layer into default Instanced/Merged layers, and those
    # (ground + road tiles) were rewritten on every HLOD build -> 34 of 41 HLOD actors changed even for interior-only edits.
    # Only exterior buildings are HLOD sources here (roads have their own owner/policy in production): exclude ground/roads.
    excluded = 0
    for a in B.actors.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor) and str(a.get_folder_path()).split("/")[0] in ("Ground", "Roads"):
            a.static_mesh_component.set_editor_property("enable_auto_lod_generation", False)
            excluded += 1
    blayer = layers[pkg["assign"]["buildings"]]
    placed = []
    for r in pil["buildings"]:
        x, y = r["centroid_enu"]
        if not (win[0] <= x <= win[2] and win[1] <= y <= win[3]):
            continue
        a = "%s/SM_OWS_%s" % (B.PILOTDIR, B.short(r["id"]))
        if not B.eal.does_asset_exist(a):
            continue
        act = B.spawn_mesh(a, x, y, 0.0, "HL_%s" % B.short(r["id"]), "Buildings", ("OWS_Phase3A", "eow_hlodlab", r["id"]))
        act.set_editor_property("hlod_layer", blayer)
        placed.append(r["id"])
    ok = spawn_interior_streamer(rec, "Building")
    c = json.load(open(os.path.join(EOW_REG, "aperture_contracts", bid + ".json"), encoding="utf-8"))
    ex = c["entries"][0]["exit_transform_local"]
    import math
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    otypes = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2]
    door_e, door_n, yaw_out = cx + ex[0], cy + ex[1], ex[3]
    start = None
    for d in [4.0 + i for i in range(26)]:
        loc = unreal.Vector((door_e + d * math.cos(math.radians(yaw_out))) * 100, -(door_n + d * math.sin(math.radians(yaw_out))) * 100, 150.0)
        if not (unreal.SystemLibrary.box_overlap_actors(world, loc, unreal.Vector(300.0, 300.0, 100.0), otypes, unreal.Actor, []) or []):
            start = (d, loc)
            break
    start = start or (30.0, unreal.Vector((door_e + 30 * math.cos(math.radians(yaw_out))) * 100, -(door_n + 30 * math.sin(math.radians(yaw_out))) * 100, 150.0))
    ps = B.actors.spawn_actor_from_class(unreal.PlayerStart, start[1], unreal.Rotator(roll=0, pitch=0, yaw=-(yaw_out + 180.0)))
    ps.set_actor_label("EOW_HLOD_PlayerStart_vehicle")
    ps.set_editor_property("is_spatially_loaded", False)
    B.level_sub.save_current_level()
    REP["map"] = {"path": HLOD_SRC_MAP, "building": bid, "window_m": HLOD_WINDOW_M, "ground_tiles": n_ground, "roads": n_roads,
                  "buildings": len(placed), "building_ids": placed, "interior_streamer": ok, "player_start_from_door_m": start[0],
                  "hlod_layer_buildings": pkg["assign"]["buildings"], "ground_road_actors_excluded_from_hlod": excluded}


def run():
    B.ensure_materials()
    B.MI["Ground"] = unreal.load_asset("/Game/Tricity_UT/Environment/Materials/MI_Env_Soil")
    pil = B.J("pilot_prepared.json")
    con = B.J("construction_prepared.json")
    rep_ids = set(pil["representative_lod_set"].values())
    street = pil["reference_street"]
    if BATCH == "atlas":
        return
    if BATCH == "validate":
        import ows_validate
        ows_validate.run(REP, B, promote=os.environ.get("OWS_PROMOTE") == "1")
        return
    if BATCH == "eowlab":
        build_eow_lab(pil)
        return
    if BATCH == "eow_mission":
        build_mission_level(pil)
        return
    if BATCH == "g1lab":              # PG_Streaming_V4 G1: small exterior + expanded interior + one live mapped window
        import g1_lab_ue
        importlib.reload(g1_lab_ue)
        g1_lab_ue.build(B, REP, pil)
        return
    if BATCH == "hlodlab":            # V5 lab source map (+ HLOD layer assets from OWS_HLOD_PKG)
        build_hlod_lab(pil)
        return
    if BATCH == "hlod_inventory":     # V5: actor descriptors of the WP lab (class, label, package, HLOD layer) without loading actors
        wp_map = os.environ.get("OWS_WP_MAP") or (HLOD_SRC_MAP + "_WP")
        B.level_sub.load_level(wp_map)
        inv = []
        for d in unreal.WorldPartitionBlueprintLibrary.get_actor_descs() or []:
            row = {}
            for k in ("native_class", "label", "name", "actor_package", "actor_path", "hlod_layer", "is_spatially_loaded", "guid", "bounds"):
                try:
                    v = d.get_editor_property(k)
                    row[k] = str(v) if not isinstance(v, (bool, int, float)) else v
                except Exception:
                    pass
            inv.append(row)
        REP["inventory"] = inv
        REP["map"] = wp_map
        return
    if BATCH == "hlod_layers":        # V5 HLOD-only change: update the HLOD layer assets from a new HLOD package version
        apply_hlod_package(os.environ["OWS_HLOD_PKG"])
        return
    if BATCH == "one_exterior":       # V5 neighbourhood / exterior change: rebuild exactly ONLY_ID's exterior (honours STAGE)
        todo = [r for r in pil["buildings"] if r["id"] == ONLY_ID]
        REP["total"] = len(todo)
        for r in todo:
            build_one(r, arch_kit.Building, B.PILOTDIR, "OWS")
        return
    if BATCH == "enterable3":     # interior extraction: new exterior shells + interior meshes for the enterable buildings
        todo = [r for r in pil["buildings"] if r["id"] in pil["enterable"].values() and (not ONLY_ID or r["id"] == ONLY_ID)]
        REP["total"] = len(todo) * 2
        for r in todo:
            build_one(r, arch_kit.Building, B.PILOTDIR, "OWS")
            if os.environ.get("OWS_EXTERIOR_ONLY") != "1":   # exterior-only upgrade: the interior mesh is not rebuilt
                build_interior_one(r)
            heartbeat(stage="asset_done", asset_id=r["id"])
        return
    if BATCH == "interior_levels":
        build_interior_levels(pil)
        return
    if BATCH == "pilot_interiors":
        patch_pilot_interiors(pil)
        return
    if BATCH in ("rep6", "refstreet", "pilot_rest") and not (BATCH == "refstreet" and os.environ.get("OWS_MAP_ONLY") == "1"):
        if BATCH == "rep6":
            todo = [r for r in pil["buildings"] if r["id"] in rep_ids]
        elif BATCH == "refstreet":
            todo = [r for r in pil["buildings"] if r["road_id"] == street or r["id"] in pil["enterable"].values()]
        else:
            todo = [r for r in pil["buildings"] if r["id"] not in rep_ids]
        REP["total"] = len(todo)
        for r in todo:
            build_one(r, arch_kit.Building, B.PILOTDIR, "OWS")
            heartbeat(stage="asset_done", asset_id=r["id"], done=REP["built"] + REP["skipped"], total=len(todo))
    if BATCH in ("con4", "con_rest"):
        seen, todo = set(), []
        for r in con["buildings"]:
            st = r.get("construction_stage")
            if BATCH == "con4" and st in (5, 7, 8, 9) and st not in seen:
                seen.add(st); todo.append(r)
        if BATCH == "con_rest":
            todo = con["buildings"]
        REP["total"] = len(todo)
        for r in todo:
            build_one(r, arch_kit.Construction, B.CONDIR, "OWSC")
            heartbeat(stage="asset_done", asset_id=r["id"], done=REP["built"] + REP["skipped"], total=len(todo))
        if BATCH == "con_rest":
            B.build_brick_and_sand_kit()
    if BATCH == "context":
        heartbeat(stage="context")
        assets = json.load(open(os.path.join(B.P3A, "ue_assets.json")))
        assets["context"] = B.build_context()
        json.dump(assets, open(os.path.join(B.P3A, "ue_assets.json"), "w"), indent=1)
    if BATCH in ("lodlab", "refstreet"):
        assets = json.load(open(os.path.join(B.P3A, "ue_assets.json")))
        for r in pil["buildings"]:
            p = "%s/SM_OWS_%s" % (B.PILOTDIR, B.short(r["id"]))
            if B.eal.does_asset_exist(p):
                assets.setdefault("pilot", {}).setdefault(r["id"], {})["asset"] = p
        for r in con["buildings"]:
            p = "%s/SM_OWSC_%s" % (B.CONDIR, B.short(r["id"]))
            if B.eal.does_asset_exist(p):
                assets.setdefault("construction", {}).setdefault(r["id"], {})["asset"] = p
        if BATCH == "lodlab":
            B.build_lod_lab(assets)
        else:
            build_ref_street_map(assets, pil)


REF_MAP = B.MAPDIR + "/OWS_RefStreet"


def build_ref_street_map(assets, pil):
    """Reference-street quality map: street buildings + enterable buildings + dressing, ground, roads; no context massing."""
    import math
    B.level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if B.eal.does_asset_exist(REF_MAP):
        B.eal.delete_asset(REF_MAP)
    if not B.level_sub.new_level_from_template(REF_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + REF_MAP)
    B.setup_template_level()
    win = (40.0, -580.0, 320.0, -290.0)
    n_ground = B.place_ground(win, "Ground")
    n_roads = B.place_roads(win, "Roads", ("OWS_Phase3A", "refstreet"))
    ids = [r for r in pil["buildings"] if win[0] <= r["centroid_enu"][0] <= win[2] and win[1] <= r["centroid_enu"][1] <= win[3]]
    placed = 0
    for rec in ids:
        a = assets["pilot"].get(rec["id"], {}).get("asset")
        if not a or not B.eal.does_asset_exist(a):
            continue
        x, y = rec["centroid_enu"]
        B.spawn_mesh(a, x, y, 0.0, "OWS_%s_%s" % (rec["category"], B.short(rec["id"])), "Buildings/" + rec["category"],
                     ("OWS_Phase3A", "refstreet", rec["id"], rec["category"], rec.get("enterable", "exterior_only")))
        placed += 1
        if rec.get("interior") and spawn_interior_streamer(rec, "Buildings/InteriorStreamers"):
            REP.setdefault("interior_streamers", []).append(rec["id"])
            continue                  # interior geometry + lights live in L_INT_<id> (doc 11)
        for (lx, ly, lz) in (rec.get("interior") or {}).get("lights", []):
            L = B.actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector((x + lx) * 100, -(y + ly) * 100, lz * 100))
            lc = L.point_light_component
            lc.set_mobility(unreal.ComponentMobility.MOVABLE)
            lc.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
            lc.set_editor_property("intensity", 1500.0)
            lc.set_editor_property("attenuation_radius", 700.0)
            lc.set_editor_property("source_length", 120.0)
    dres = B.J("street_dressing.json")
    batches = {}
    for it in dres["items"]:
        key = (it["asset"], it["collision"], tuple(it["cull_m"]))
        tr = unreal.Transform(location=unreal.Vector(it["x"] * 100, -it["y"] * 100, 0.0), rotation=unreal.Rotator(roll=0, pitch=0, yaw=-float(it["yaw"])),
                              scale=unreal.Vector(1, 1, 1))
        batches.setdefault(key, []).append(tr)
    inst = B.actors.spawn_actor_from_class(unreal.TricityPropInstancer, unreal.Vector(0, 0, 0))
    out = []
    for (path, coll, cull), ts in batches.items():
        sm = unreal.load_asset(path)
        if sm is None:
            REP["errors"].append({"id": path, "error": "missing dressing asset"})
            continue
        b = unreal.TricityPropBatch()
        b.set_editor_property("mesh", sm)
        b.set_editor_property("instances", ts)
        b.set_editor_property("cull_start", int(cull[0]))
        b.set_editor_property("cull_end", int(cull[1]))
        b.set_editor_property("collision", coll)
        out.append(b)
    inst.set_editor_property("batches", out)
    inst.set_actor_label("OWS_RefStreet_Dressing")
    ps = B.actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(182.24 * 100, 434.70 * 100, 150.0), unreal.Rotator(roll=0, pitch=0, yaw=-36.8))
    ps.set_actor_label("OWS_PlayerStart")
    B.level_sub.save_current_level()
    REP["map"] = {"path": REF_MAP, "ground_tiles": n_ground, "road_meshes": n_roads, "buildings": placed, "dressing_items": len(dres["items"]),
                  "dressing_batches": len(out)}


try:
    heartbeat(stage="start")
    run()
    REP["status"] = "ok" if not REP["errors"] else "errors"
except Exception:
    import traceback
    REP["status"] = "FAILED"
    REP["traceback"] = traceback.format_exc()
    unreal.log_error("[OWSBATCH] FAILED\n" + REP["traceback"])
REP["finished_utc"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
REP["seconds"] = round(time.time() - T0, 1)
REP["mem_end_mb"] = mem_mb()
json.dump(REP, open(os.path.join(OUTDIR, "%s_report.json" % BATCH), "w"), indent=1)
heartbeat(stage="finished", status=REP["status"])
unreal.SystemLibrary.quit_editor()

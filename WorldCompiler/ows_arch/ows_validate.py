"""Validate staged Phase 3A building assets after a reload from disk, then (optionally) promote them to production.

Runs inside UnrealEditor-Cmd as batch "validate" (ows_batch_ue.py). Inputs: the staged build reports <batch>_report.json
whose run_id equals env OWS_STAGE_RUN_ID (stale or foreign reports are rejected). Per asset and per LOD it checks:
  lod count, section count > 0, triangle count (actual mesh data, read back with GeometryScript) vs the generator,
  strictly fewer triangles than LOD0 for LOD1+, material of every section (LOD2/3: MI_OWS_FacadeFar -> M_OWS_FacadeFar_v2
  -> T_OWS_FacadeAtlas), and UV bounds of the far LODs (atlas space).
A check that cannot run counts as a failure. Production assets are replaced only when the staged asset passes everything.
"""
import json
import os
import time

import unreal

OUTDIR = "D:/uegame/amityhorror/Saved/TricityCaptures/OWS_Phase3A/batches"
FAR_MI = "/Game/Tricity_UT/OWS_Phase3A/Materials/MI_OWS_FacadeFar"
FAR_M = "/Game/Tricity_UT/OWS_Phase3A/Materials/M_OWS_FacadeFar_v2"
ATLAS = "/Game/Tricity_UT/OWS_Phase3A/Materials/T_OWS_FacadeAtlas"
TRI_TOL = 0.02


def _obj_path(o):
    return o.get_path_name().split(".")[0] if o else None


def _find_uv_bounds_fn():
    """Return (label, fn(dynamic_mesh) -> (umin, vmin, umax, vmax)) using whatever this engine exposes; None if nothing fits."""
    cands = []
    for cname in dir(unreal):
        if not cname.startswith("GeometryScript"):
            continue
        c = getattr(unreal, cname)
        for m in dir(c):
            if "uv" in m.lower() and ("bound" in m.lower() or "size_info" in m.lower()):
                cands.append((cname, m))
    for cname, m in cands:
        fn = getattr(getattr(unreal, cname), m)

        def run(dm, fn=fn):
            r = fn(dm, 0)
            for x in (r if isinstance(r, (tuple, list)) else [r]):
                if isinstance(x, unreal.Box2D):
                    return (x.min.x, x.min.y, x.max.x, x.max.y)
            raise RuntimeError("no Box2D in result")
        return ("%s.%s" % (cname, m), run)
    return None


def lod_mesh_data(GS_AU, sm, lod):
    dm = unreal.DynamicMesh()
    opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    rl = unreal.GeometryScriptMeshReadLOD()
    rl.set_editor_property("lod_type", unreal.GeometryScriptLODType.SOURCE_MODEL)
    rl.set_editor_property("lod_index", lod)
    res = GS_AU.copy_mesh_from_static_mesh(sm, dm, opts, rl)
    tris = dm.get_triangle_count()
    return dm, tris, str(res)


def validate_asset(entry, B, GS_AU, uvfn):
    path = entry["path"]
    out = {"id": entry["id"], "staged": path, "production": entry.get("production_path"), "checks": [], "lods": []}

    def check(name, ok, detail=""):
        out["checks"].append({"check": name, "ok": bool(ok), "detail": detail})
        return ok

    sm = unreal.load_asset(path)
    if not check("loads_from_disk", sm is not None, path):
        out["pass"] = False
        return out
    want = entry.get("geo_tris") or entry.get("tris") or []
    n = B.ses.get_lod_count(sm)
    check("lod_count", n == len(want), "%d (expected %d)" % (n, len(want)))
    mats = sm.get_editor_property("static_materials")
    tris_by_lod = []
    for lod in range(n):
        L = {"lod": lod}
        try:
            secs = sm.get_num_sections(lod)
        except Exception as ex:
            secs = -1
            L["sections_error"] = str(ex)[:120]
        L["sections"] = secs
        check("L%d_sections" % lod, secs > 0, str(secs))
        try:
            dm, tris, _ = lod_mesh_data(GS_AU, sm, lod)
            L["tris"] = tris
            tris_by_lod.append(tris)
            if lod < len(want):
                rel = abs(tris - want[lod]) / max(1, want[lod])
                check("L%d_tris_match_generator" % lod, rel <= TRI_TOL, "%d vs %d" % (tris, want[lod]))
            if lod > 0:
                check("L%d_fewer_tris_than_L0" % lod, tris < tris_by_lod[0], "%d < %d" % (tris, tris_by_lod[0]))
            atlas_lod = lod < len(entry.get("lod_material_paths") or []) and entry["lod_material_paths"][lod] == [FAR_MI]
            if atlas_lod and uvfn:
                try:
                    b = uvfn[1](dm)
                    L["uv_bounds"] = [round(x, 4) for x in b]
                    check("L%d_uv_in_atlas" % lod, b[0] >= -0.01 and b[1] >= -0.01 and b[2] <= 1.01 and b[3] <= 1.01, str(L["uv_bounds"]))
                except Exception as ex:
                    check("L%d_uv_in_atlas" % lod, False, "uv read failed: %s" % str(ex)[:100])
            elif atlas_lod:
                check("L%d_uv_in_atlas" % lod, False, "no UV-bounds function in this engine build")
        except Exception as ex:
            check("L%d_mesh_data" % lod, False, str(ex)[:160])
        names = []
        for k in range(max(0, secs)):
            slot = B.ses.get_lod_material_slot(sm, lod, k)
            mi = mats[slot].get_editor_property("material_interface") if 0 <= slot < len(mats) else None
            names.append(_obj_path(mi) if mi else "slot%d" % slot)
        L["materials"] = names
        exp = (entry.get("lod_material_paths") or [])
        if lod < len(exp):
            check("L%d_materials_match_generator" % lod, sorted(set(names)) == exp[lod],
                  "got %s want %s" % ([x.rsplit("/", 1)[-1] for x in sorted(set(names))], [x.rsplit("/", 1)[-1] for x in exp[lod]]))
            if exp[lod] == [FAR_MI]:
                check("L%d_all_sections_FacadeFar" % lod, bool(names) and all(x == FAR_MI for x in names), str(len(names)))
        else:
            check("L%d_materials_expected_known" % lod, False, "no generator material list")
        out["lods"].append(L)
    far = unreal.load_asset(FAR_MI)
    if far is not None:
        parent = far.get_editor_property("parent")
        tex = B.mel.get_material_instance_texture_parameter_value(far, "Atlas")
        check("far_mi_parent_v2", _obj_path(parent) == FAR_M, _obj_path(parent))
        check("far_mi_atlas_texture", _obj_path(tex) == ATLAS, _obj_path(tex))
    else:
        check("far_mi_exists", False, FAR_MI)
    out["pass"] = all(c["ok"] for c in out["checks"])
    return out


def run(REP, B, promote=False):
    stage_run = os.environ.get("OWS_STAGE_RUN_ID")
    GS_AU = getattr(unreal, "GeometryScript_AssetUtils", None)
    uvfn = _find_uv_bounds_fn()
    REP["uv_bounds_function"] = uvfn[0] if uvfn else None
    entries, rejected = [], []
    for name in [n for n in os.environ.get("OWS_VALIDATE_BATCHES", "rep6,con4").split(",") if n]:
        p = os.path.join(OUTDIR, "%s_report.json" % name)
        if not os.path.exists(p):
            rejected.append({"report": name, "reason": "missing"})
            continue
        r = json.load(open(p))
        if r.get("run_id") != stage_run or not r.get("staged") or r.get("status") != "ok" or not r.get("finished_utc"):
            rejected.append({"report": name, "reason": "stale or failed", "run_id": r.get("run_id"), "expected": stage_run,
                             "staged": r.get("staged"), "status": r.get("status")})
            continue
        entries += [e for e in r["assets"] if e.get("status") == "built"]
    REP["rejected_reports"] = rejected
    REP["validated"] = []
    for e in entries:
        v = validate_asset(e, B, GS_AU, uvfn)
        REP["validated"].append(v)
        unreal.log("[OWSVALID] %s pass=%s failed=%s" % (v["staged"], v["pass"], [c["check"] for c in v["checks"] if not c["ok"]]))
    REP["passed"] = sum(1 for v in REP["validated"] if v["pass"])
    REP["failed"] = len(REP["validated"]) - REP["passed"]
    REP["promoted"] = []
    if promote and not rejected:
        man_p = os.path.join(OUTDIR, "manifest.json")
        man = json.load(open(man_p)) if os.path.exists(man_p) else {"assets": {}}
        by_staged = {e["path"]: e for e in entries}
        for v in REP["validated"]:
            if not v["pass"] or not v.get("production"):
                continue
            prod, staged = v["production"], v["staged"]
            if B.eal.does_asset_exist(prod):
                B.eal.delete_asset(prod)            # only now: the replacement passed validation after a reload
            if not B.eal.rename_asset(staged, prod):
                REP["errors"].append({"id": v["id"], "error": "promote rename failed %s -> %s" % (staged, prod)})
                continue
            e = by_staged[staged]
            man["assets"][prod] = {"hash": e.get("hash"), "id": e["id"], "promoted_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                                   "stage_run_id": stage_run, "validate_run_id": REP.get("run_id")}
            REP["promoted"].append(prod)
        json.dump(man, open(man_p, "w"), indent=1)
    elif promote:
        REP["errors"].append({"id": "promotion", "error": "skipped: staged reports rejected"})
    if REP["failed"]:
        REP["errors"].append({"id": "validation", "error": "%d of %d staged assets failed" % (REP["failed"], len(REP["validated"]))})

"""M3.6 debug probe (read-only): marking triangles inside the built v4 visual meshes."""
import json
import unreal
GA = unreal.GeometryScript_AssetUtils
GQ = unreal.GeometryScript_MeshQueries
GM = unreal.GeometryScript_Materials
out = {}
for cid in ("COR_CHD_PURV_MARG_A_c001", "COR_CHD_PURV_MARG_A_c002"):
    sm = unreal.load_asset("/Game/Tricity_UT/Experiments/M36/Meshes/PURV_MARG_PILOT_A/SM_V4Vis_" + cid)
    slots = [str(m.material_slot_name) for m in sm.get_editor_property("static_materials")]
    dm = unreal.DynamicMesh()
    opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    req = unreal.GeometryScriptMeshReadLOD()
    res = GA.copy_mesh_from_static_mesh(sm, dm, opts, req)
    tris = []
    n = GQ.get_num_triangle_i_ds(dm)
    mi = slots.index("marking_white")
    for t in range(n):
        mid = GM.get_triangle_material_id(dm, t)
        mid = mid[0] if isinstance(mid, (tuple, list)) else mid
        if mid != mi:
            continue
        r = GQ.get_triangle_positions(dm, t)
        vs = [v for v in r if isinstance(v, unreal.Vector)]
        tris.append([[round(v.x, 1), round(v.y, 1), round(v.z, 1)] for v in vs])
    out[cid] = {"slots": slots, "num_tris": n, "marking_tris": len(tris), "tris": tris}
open(r"D:\uegame\amityhorror_build\M36\probe_mesh.json", "w").write(json.dumps(out))
unreal.log("[M36] DONE mesh probe")

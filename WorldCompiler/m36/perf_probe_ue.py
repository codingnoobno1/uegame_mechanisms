"""M3.6 read-only performance probe: shader statistics per road MI, mesh triangle/section counts, actor/instance counts in the pilot map."""
import json
import unreal
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
out = {"materials": {}, "v4_meshes": {}, "level": {}}
for ap in eal.list_assets("/Game/Tricity_UT/Experiments/M36/Materials", recursive=False):
    a = unreal.load_asset(ap)
    if isinstance(a, unreal.MaterialInterface):
        try:
            st = mel.get_statistics(a)
            out["materials"][a.get_name()] = {"ps": st.num_pixel_shader_instructions, "vs": st.num_vertex_shader_instructions,
                                               "tex_samples_ps": st.num_pixel_texture_samples, "samplers": st.num_samplers}
        except Exception as exc:
            out["materials"][a.get_name()] = {"error": str(exc)}
tv = tc = 0
for ap in eal.list_assets("/Game/Tricity_UT/Experiments/M36/Meshes/PURV_MARG_PILOT_A", recursive=False):
    sm = unreal.load_asset(ap)
    if isinstance(sm, unreal.StaticMesh):
        n = sm.get_num_triangles(0) if hasattr(sm, "get_num_triangles") else None
        out["v4_meshes"][sm.get_name()] = {"tris": n, "sections": sm.get_num_sections(0), "lods": sm.get_num_lods()}
        if n:
            if "V4Vis" in sm.get_name():
                tv += n
            else:
                tc += n
out["v4_totals"] = {"visual_tris_incl_markings": tv, "collision_tris": tc}
les.load_level("/Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_Pilot")
acts = eas.get_all_level_actors()
inst = 0; comps = 0
for a in acts:
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        comps += 1
        if isinstance(c, unreal.InstancedStaticMeshComponent):
            inst += c.get_instance_count()
out["level"] = {"actors": len(acts), "static_mesh_components": comps, "instances": inst,
                "v4_road_actors": sum(1 for a in acts if a.get_actor_label().startswith("M36_Road")),
                "legacy_actors": sum(1 for a in acts if a.get_actor_label().startswith("M36_Legacy")),
                "lights": sum(1 for a in acts if isinstance(a, unreal.Light))}
open(r"D:\uegame\amityhorror\WorldCompiler\m36\M36_PERF_PROBE.json", "w").write(json.dumps(out, indent=1))
unreal.log("[M36] DONE perf probe")

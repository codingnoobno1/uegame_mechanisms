"""M3.7 structural cost probe (editor only, no game session, no input). Env M37_PROBE_MAP, M37_PROBE_OUT.
Per category (actor folder): actors, mesh components, HISM components, instances, LOD0 triangles x instances, shadow-casting instances,
plus material instruction counts of the M3.7 masters. These are scene-content numbers, NOT frame times."""
import json
import os
from collections import defaultdict

import unreal

MAP = os.environ["M37_PROBE_MAP"]
OUT = os.environ["M37_PROBE_OUT"]
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
mel = unreal.MaterialEditingLibrary


def cat_of(a):
    f = str(a.get_folder_path())
    parts = f.split("/")
    if len(parts) >= 2 and parts[0] in ("M37", "M36"):
        return "/".join(parts[:2]) if parts[1] not in ("Vegetation",) else "M37/Vegetation"
    if isinstance(a, unreal.Landscape) or "Landscape" in a.get_class().get_name():
        return "Landscape"
    return f or a.get_class().get_name()


def main():
    les.load_level(MAP)
    cats = defaultdict(lambda: defaultdict(float))
    meshes = defaultdict(int)
    for a in eas.get_all_level_actors():
        c = cat_of(a)
        cats[c]["actors"] += 1
        for comp in a.get_components_by_class(unreal.StaticMeshComponent):
            sm = comp.get_editor_property("static_mesh")
            if sm is None:
                continue
            tris = sm.get_num_triangles(0)
            if isinstance(comp, unreal.InstancedStaticMeshComponent):
                n = comp.get_instance_count()
                cats[c]["hism_components"] += 1
                cats[c]["instances"] += n
                cats[c]["tris_lod0_x_instances"] += tris * n
                if comp.get_editor_property("cast_shadow"):
                    cats[c]["shadow_instances"] += n
                meshes[sm.get_path_name().split(".")[0]] += n
            else:
                cats[c]["mesh_components"] += 1
                cats[c]["tris_lod0"] += tris
        for lc in a.get_components_by_class(unreal.LightComponent):
            cats[c]["lights"] += 1
        if "Landscape" in a.get_class().get_name():
            cats[c]["landscape_components"] += len(a.get_components_by_class(unreal.LandscapeComponent))
    mats = {}
    for p in ("M_M37_RoadSurface", "M_M37_Landscape_V2", "M_M37_Facade", "M_M37_SimpleSurface", "M_M37_LampEmissive", "M_RoadV4_Paint"):
        m = unreal.load_asset("/Game/Tricity_UT/Experiments/M37/Materials/" + p)
        if m:
            st = mel.get_statistics(m)
            mats[p] = {"ps": st.num_pixel_shader_instructions, "vs": st.num_vertex_shader_instructions, "samples": st.num_pixel_texture_samples}
    rep = {"map": MAP, "categories": {k: {kk: int(vv) for kk, vv in v.items()} for k, v in sorted(cats.items())},
           "top_instanced_meshes": sorted(meshes.items(), key=lambda x: -x[1])[:25], "materials": mats,
           "note": "scene-content inventory from the editor; frame time, GPU time, draw calls and VRAM need a game session"}
    with open(OUT, "w") as f:
        json.dump(rep, f, indent=1)
    unreal.log("[M37Cost] DONE " + OUT)


main()

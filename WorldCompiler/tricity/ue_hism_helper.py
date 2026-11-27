"""Reusable UE 5.3 HISM actor spawner (works with pure Python SubobjectDataSubsystem
OR compiled C++ UTricityTerrainEditorLibrary, zero UBT dependency required)."""
import unreal


def spawn_hism_container_actor(world, label, folder_path):
    """Spawn a clean level Actor with a SceneComponent root for holding serialized HISM components."""
    tlib = getattr(unreal, "TricityTerrainEditorLibrary", None)
    if tlib is not None and hasattr(tlib, "spawn_tile_vegetation_actor"):
        act = tlib.spawn_tile_vegetation_actor(world, label, unreal.Name(folder_path))
        if act is not None:
            return act, None

    actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    act = actors_sub.spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator())
    act.set_actor_label(label)
    if folder_path:
        act.set_folder_path(folder_path)

    handles = sds.k2_gather_subobject_data_for_instance(act)
    root_handle = handles[0]
    p_root = unreal.AddNewSubobjectParams()
    p_root.set_editor_property("parent_handle", root_handle)
    p_root.set_editor_property("new_class", unreal.SceneComponent)
    sc_handle, _ = sds.add_new_subobject(p_root)
    return act, (sc_handle if sc_handle else root_handle)


def add_hism_instances(actor, parent_handle, comp_name, static_mesh, transforms,
                       enable_collision=False, cast_shadow=True,
                       start_cull_cm=0, end_cull_cm=25000):
    """Attach a serialized HierarchicalInstancedStaticMeshComponent to `actor` and populate instances."""
    if not transforms or static_mesh is None:
        return 0

    tlib = getattr(unreal, "TricityTerrainEditorLibrary", None)
    if parent_handle is None and tlib is not None and hasattr(tlib, "add_hism_component_to_actor"):
        return int(tlib.add_hism_component_to_actor(
            actor, comp_name, static_mesh, transforms,
            bool(enable_collision), bool(cast_shadow),
            int(start_cull_cm), int(end_cull_cm),
        ))

    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    bplib = unreal.SubobjectDataBlueprintFunctionLibrary
    if parent_handle is None:
        handles = sds.k2_gather_subobject_data_for_instance(actor)
        parent_handle = handles[1] if len(handles) > 1 else handles[0]

    p_hism = unreal.AddNewSubobjectParams()
    p_hism.set_editor_property("parent_handle", parent_handle)
    p_hism.set_editor_property("new_class", unreal.HierarchicalInstancedStaticMeshComponent)
    h_handle, fail = sds.add_new_subobject(p_hism)
    hism = bplib.get_object(bplib.get_data(h_handle))
    if hism is None:
        raise RuntimeError(f"Failed to create HISM {comp_name} on {actor.get_actor_label()}: {fail}")

    hism.set_static_mesh(static_mesh)
    hism.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    hism.set_editor_property("cast_shadow", bool(cast_shadow))
    if enable_collision:
        hism.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
        hism.set_collision_profile_name("BlockAll")
    else:
        hism.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    hism.set_cull_distances(int(start_cull_cm), int(end_cull_cm))
    # Prevent foliage meshes with broken low-poly (<250 tri) billboard LOD4 from rendering as grey blobs
    try:
        sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        n_lods = sm_sub.get_lod_count(static_mesh)
        if n_lods >= 3 and static_mesh.get_num_triangles(n_lods - 1) < 250:
            hism.set_editor_property("forced_lod_model", min(3, n_lods - 1))
    except Exception:
        pass
    hism.add_instances(transforms, False, True)
    return int(hism.get_instance_count())

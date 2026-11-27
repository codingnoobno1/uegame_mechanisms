"""Derive WorldCompiler/m35/build_m35_playable_ue.py from Antigravity's setup_corridor_82a_sukhna_ue.py (kept unmodified as reference).
Every replacement must match exactly once. Run: python patch_builder.py"""
from pathlib import Path

HERE = Path(__file__).resolve().parent
src = (HERE.parent / "setup_corridor_82a_sukhna_ue.py").read_text(encoding="utf-8")
s = src


def rep(a, b, tag):
    global s
    n = s.count(a)
    if n != 1:
        raise SystemExit("patch %s: expected 1 match, got %d" % (tag, n))
    s = s.replace(a, b)


rep('"""Phase M3.3 + M3.5 UE 5.3.2 Builder', '''"""M35 builder (claude-ows), derived from Antigravity's setup_corridor_82a_sukhna_ue.py (Phase M3.3 + M3.5 UE 5.3.2 Builder)
M35 changes: route-band chunk selection (m35_selection.json), RL_LAYER_DIR fix, visual LOD0/1/2 from layer subsets,
real-collision Z for start / goal / markers, collision-enabled arrival pad + ATricityArrivalZone, M35 GameMode
(SportsCar pawn + ATricityMultiplayerPlayerController -> TricitySelectDest / GPS), non-reentrant guard (no slate callbacks).
Run ONLY via UnrealEditor-Cmd -ExecutePythonScript (single synchronous pass; never from a tick callback).

Original description:
Phase M3.3 + M3.5 UE 5.3.2 Builder''', "doc")
rep('MAP_DIR = "/Game/Tricity_UT/Corridor/Maps"\nMESH_DIR = "/Game/Tricity_UT/Corridor/Meshes"\nMAP_SRC = f"{MAP_DIR}/LV_Tricity_82A_Sukhna_Corridor_Src"',
    'MAP_DIR = "/Game/Tricity_UT/Gameplay"\nMESH_DIR = "/Game/Tricity_UT/Gameplay/M35/Meshes"\nMAP_SRC = f"{MAP_DIR}/LV_Tricity_M35_Playable_Src"', "paths")
rep('RL_LAYER_DIR = "/Game/Tricity_UT/RoadLab/Layers"', 'RL_LAYER_DIR = "/Game/Tricity_UT/RoadLab/Materials/Layers"   # M35 fix (was .../RoadLab/Layers: no such folder)', "layers")
rep('REPORT_OUT = ROOT / "WorldCompiler" / "design" / "RoadArchitecture" / "M3_Delivery" / "data" / "m35_corridor_ue_build_report.json"',
    'REPORT_OUT = ROOT / "WorldCompiler" / "m35" / "M35_WORLD_BUILD_REPORT.json"\nSEL = json.loads((ROOT / "WorldCompiler" / "m35" / "m35_selection.json").read_text(encoding="utf-8"))\nLOD_REPORT = ROOT / "WorldCompiler" / "m35" / "M35_LOD_REGISTRY.json"\nLOD_LOG = []\n_BUILD_ACTIVE = False', "report")

# ---- visual chunk: LOD0 (all layers) + LOD1 / LOD2 (existing LOD1_LAYERS / LOD2_LAYERS constants, previously unused)
rep('''    dm = unreal.DynamicMesh()
    used = []
    for lname in VISUAL_LAYER_ORDER:''', '''    used = [ln for ln in VISUAL_LAYER_ORDER if layers.get(ln) and layers[ln].get("t")]
    if not used:
        return None

    def _mesh_for(names):
        dmx = unreal.DynamicMesh()
        for lname in names:
            ld = layers[lname]
            lox, loy = ld.get("origin", [ox, oy])
            dx_o, dy_o = float(lox) - ox, float(loy) - oy
            bufx = unreal.GeometryScriptSimpleMeshBuffers()
            bufx.vertices = [unreal.Vector((v[0] + dx_o) * M, -(v[1] + dy_o) * M, v[2] * M) for v in ld["v"]]
            bufx.uv0 = [unreal.Vector2D((v[0] + lox) / 4.0, -(v[1] + loy) / 4.0) for v in ld["v"]]
            bufx.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in ld["t"]]
            tmpx = unreal.DynamicMesh()
            GS_E.append_buffers_to_mesh(tmpx, bufx)
            GS_M.enable_material_i_ds(tmpx)
            mid = used.index(lname)                      # same material slot index in every LOD
            if mid > 0:
                GS_M.remap_material_i_ds(tmpx, 0, mid)
            GS_E.append_mesh(dmx, tmpx, unreal.Transform())
        return dmx

    lod_meshes = [_mesh_for(used)]
    for subset in (LOD1_LAYERS, LOD2_LAYERS):
        names = [ln for ln in used if ln in subset]
        if names:
            lod_meshes.append(_mesh_for(names))
    dm = lod_meshes[0]
    for lname in []:''', "lod_build")
rep('''        GS_E.append_mesh(dm, tmp, unreal.Transform())
        used.append(lname)
    if not used:
        return None

    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()''', '''        GS_E.append_mesh(dm, tmp, unreal.Transform())

    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()''', "lod_loop_end")
rep('''    res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        return None
    sm.set_editor_property("static_materials", [''', '''    lod_mode = "single"
    sm = None
    if len(lod_meshes) > 1:
        try:
            res = GS_NEW.create_new_static_mesh_asset_from_mesh_lo_ds(lod_meshes, asset_path, opts)
            sm = res[0] if isinstance(res, (tuple, list)) else res
            if sm is not None:
                lod_mode = "lod%d" % len(lod_meshes)
                try:
                    ses.set_lod_screen_sizes(sm, CHOSEN_LOD_SCREENS[:len(lod_meshes)])
                except Exception as exc:
                    lod_mode += " (screen sizes default: %s)" % exc
        except Exception as exc:
            lod_mode = "single (multi-LOD API failed: %s)" % exc
            sm = None
    if sm is None:
        res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm, asset_path, opts)
        sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        return None
    LOD_LOG.append({"asset": asset_path, "layers": used, "lods": lod_mode})
    sm.set_editor_property("static_materials", [''', "lod_create")

# ---- band selection
rep('''    for vf in sorted((CORR_DIR / "visual_chunks").glob("*.json")):''', '''    for vf in [CORR_DIR / "visual_chunks" / e["file"] for e in SEL["selection"]["visual"]]:''', "sel_vis")
rep('''    for cf in sorted((CORR_DIR / "collision_chunks").glob("*.json")):''', '''    for cf in [CORR_DIR / "collision_chunks" / e["file"] for e in SEL["selection"]["collision"]]:''', "sel_col")
rep('''    for ff in sorted((CORR_DIR / "foliage_chunks").glob("*.json")):''', '''    for ff in [CORR_DIR / "foliage_chunks" / e["file"] for e in SEL["selection"]["foliage"]]:''', "sel_fol")
rep('''        for bf in sorted((CORR_DIR / "building_chunks_256m").glob("*.json")):''', '''        for bf in [CORR_DIR / "building_chunks_256m" / e["file"] for e in SEL["selection"]["buildings"]]:''', "sel_bld")

# ---- markers / start at real collision Z; arrival pad + zone; M35 game mode
rep('''            a = eas.spawn_actor_from_object(sm, unreal.Vector((goal_enu[0] + dx) * M, -(goal_enu[1] + dy) * M, 61.78 * M), unreal.Rotator())''',
    '''            a = eas.spawn_actor_from_object(sm, unreal.Vector((goal_enu[0] + dx) * M, -(goal_enu[1] + dy) * M, GOAL_Z * M), unreal.Rotator())''', "marker_z")
rep('''    goal_enu = sukhna_doc["goal_enu_m"]''', '''    goal_enu = sukhna_doc["goal_enu_m"]
    GOAL_Z = float(SEL["goal"]["z_m"])            # from real collision (m35_plan.py), not a constant''', "goal_z")
rep('''    start_enu = sukhna_doc["start_enu_m"]
    ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(start_enu[0] * M, -start_enu[1] * M, 145.0), unreal.Rotator(0.0, 0.0, -124.5))''',
    '''    start_enu = SEL["start"]["enu_m"]
    start_z = float(SEL["start"]["z_m"])
    ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(start_enu[0] * M, -start_enu[1] * M, (start_z + 1.2) * M),
                                    unreal.Rotator(0.0, 0.0, -float(SEL["start"]["heading_enu_deg"])))''', "start")
rep('''    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
''', '''    # Arrival / stopping pad (collision-enabled, flush with the road at the goal) + arrival zone (GPS select + arrival detection)
    pad = SEL["arrival_pad"]
    pz = float(pad["z_m"])
    if cube_mesh:
        pa = eas.spawn_actor_from_object(cube_mesh, unreal.Vector(pad["center_enu_m"][0] * M, -pad["center_enu_m"][1] * M, (pz - 0.15) * M),
                                         unreal.Rotator(0.0, 0.0, -float(pad["heading_enu_deg"])))
        pa.set_actor_scale3d(unreal.Vector(pad["size_m"][0], pad["size_m"][1], 0.3))
        pa.set_actor_label("M35_Sukhna_ArrivalPad")
        pa.set_folder_path("M35/Destination")
        pa.set_editor_property("is_spatially_loaded", False)     # always present: the trip must be able to end on it
        pa.static_mesh_component.set_collision_profile_name("BlockAll")
        if m_asph:
            pa.static_mesh_component.set_material(0, m_asph)
    az = eas.spawn_actor_from_class(unreal.TricityArrivalZone, unreal.Vector(pad["center_enu_m"][0] * M, -pad["center_enu_m"][1] * M, (pz + 2.0) * M),
                                    unreal.Rotator(0.0, 0.0, -float(pad["heading_enu_deg"])))
    az.set_actor_label("M35_Sukhna_ArrivalZone")
    az.set_folder_path("M35/Destination")
    az.set_editor_property("is_spatially_loaded", False)
    az.set_editor_property("zone_extent_cm", unreal.Vector(pad["size_m"][0] * 50.0 + 1000.0, pad["size_m"][1] * 50.0 + 1000.0, 600.0))

    # M35 GameMode: stock Chaos SportsCar pawn + Antigravity's controller (TricitySelectDest exec, GPS, pause menu)
    gm_path = "/Game/Tricity_UT/Gameplay/M35/BP_TricityM35GameMode"
    if not eal.does_directory_exist("/Game/Tricity_UT/Gameplay/M35"):
        eal.make_directory("/Game/Tricity_UT/Gameplay/M35")
    if eal.does_asset_exist(gm_path):
        gm_bp = unreal.load_asset(gm_path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", unreal.GameModeBase)
        gm_bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset("BP_TricityM35GameMode", "/Game/Tricity_UT/Gameplay/M35", unreal.Blueprint, f)
    cdo = unreal.get_default_object(gm_bp.generated_class())
    cdo.set_editor_property("default_pawn_class", unreal.load_asset("/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn").generated_class())
    cdo.set_editor_property("player_controller_class", unreal.TricityMultiplayerPlayerController)
    unreal.BlueprintEditorLibrary.compile_blueprint(gm_bp)
    eal.save_loaded_asset(gm_bp)
    world.get_world_settings().set_editor_property("default_game_mode", gm_bp.generated_class())

    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    LOD_REPORT.write_text(json.dumps({"schema": "m35-lod-registry-v1", "lod_screen_sizes": CHOSEN_LOD_SCREENS,
                                      "lod1_layers": sorted(LOD1_LAYERS), "lod2_layers": sorted(LOD2_LAYERS),
                                      "collision": "separate collision chunks on CollisionGrid (independent of visual LODs)",
                                      "visual_chunks": LOD_LOG}, indent=1), encoding="utf-8")
''', "save")
rep('''        "source_map": MAP_SRC,''', '''        "source_map": MAP_SRC,
        "selection_counts": SEL["counts"], "start": SEL["start"], "goal": SEL["goal"], "arrival_pad": SEL["arrival_pad"],
        "visual_lod_modes": sorted({e["lods"] for e in LOD_LOG}),''', "report_fields")
rep('''if __name__ == "__main__":''', '''def guarded_main():
    # non-reentrant: one synchronous build per process, never nested inside another load/save or from a tick callback
    global _BUILD_ACTIVE
    if _BUILD_ACTIVE:
        raise RuntimeError("M35 build already running in this process")
    if les.is_in_play_in_editor():
        raise RuntimeError("refusing to build during PIE")
    _BUILD_ACTIVE = True
    try:
        main()
    finally:
        _BUILD_ACTIVE = False


if __name__ == "__main__":''', "guard")
s = s.replace("\n    main()\n", "\n    guarded_main()\n") if s.rstrip().endswith("main()") else s
(HERE / "build_m35_playable_ue.py").write_text(s, encoding="utf-8")
print("build_m35_playable_ue.py written,", len(s.splitlines()), "lines")

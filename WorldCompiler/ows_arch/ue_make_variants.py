"""Duplicate the non-WP pilot source map into grid-variant sources (isolated folder only).
OWS_Pilot_G256 / OWS_Pilot_G128 / OWS_Pilot_G128T ; in G128T the collision-critical ground + road actors use RuntimeGrid=TerrainGrid."""
import json
import os
import unreal

MAPDIR = "/Game/Tricity_UT/OWS_Phase3A/Maps"
SRC = MAPDIR + "/OWS_PilotSouth_Src"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "design", "OpenWorldStreaming", "phase3a", "ue_variants_report.json")
eal = unreal.EditorAssetLibrary
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
R = {"variants": {}}
try:
    level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    for name in ("OWS_Pilot_G256", "OWS_Pilot_G128", "OWS_Pilot_G128T"):
        dst = MAPDIR + "/" + name
        if eal.does_asset_exist(dst):
            eal.delete_asset(dst)
        ok = eal.duplicate_asset(SRC, dst)
        R["variants"][name] = {"duplicated": bool(ok)}
    level_sub.load_level(MAPDIR + "/OWS_Pilot_G128T")
    n = 0
    for a in actors.get_all_level_actors():
        tags = [str(t) for t in a.get_editor_property("tags")]
        if "ground" in tags or any(t in tags for t in ("asphalt", "kerb", "pavement", "footpath")):
            a.set_editor_property("runtime_grid", "TerrainGrid")
            n += 1
    level_sub.save_current_level()
    R["variants"]["OWS_Pilot_G128T"]["terrain_grid_actors"] = n
    R["status"] = "ok"
except Exception:
    import traceback
    R["status"] = "FAILED"
    R["traceback"] = traceback.format_exc()
json.dump(R, open(OUT, "w"), indent=1)
unreal.SystemLibrary.quit_editor()

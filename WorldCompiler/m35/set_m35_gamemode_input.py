# Editor script: point BP_TricityM35GameMode.VehicleInputContext at the vehicle template IMC_Default (hard ref -> cooked) and save.
import unreal
bp = unreal.load_asset("/Game/Tricity_UT/Gameplay/M35/BP_TricityM35GameMode")
imc = unreal.load_asset("/Game/VehicleTemplate/Input/IMC_Default")
cdo = unreal.get_default_object(bp.generated_class())
cdo.set_editor_property("vehicle_input_context", imc)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
ok = unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
unreal.log("[M35_GM_INPUT] set=%s saved=%s parent_ok=%s" % (cdo.get_editor_property("vehicle_input_context"), ok, isinstance(cdo, unreal.TricityM35GameMode)))

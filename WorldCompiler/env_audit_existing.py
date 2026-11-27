"""Read-only audit of existing lighting, candidate scanned materials/textures, and SportsCar wheel/material setup.

Run headless:
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/env_audit_existing.py" ^
      -unattended -nosplash -nullrhi -noxgeshadercompile
"""
import json
from pathlib import Path
import unreal

OUT = Path("D:/uegame/amityhorror/Saved/TricityCaptures/EnvironmentLab/existing_audit.json")
OUT.parent.mkdir(parents=True, exist_ok=True)

level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def safe_prop(obj, prop, default=None):
    try:
        v = obj.get_editor_property(prop)
        if isinstance(v, unreal.LinearColor):
            return [round(v.r, 4), round(v.g, 4), round(v.b, 4), round(v.a, 4)]
        if isinstance(v, unreal.Color):
            return [v.r, v.g, v.b, v.a]
        if isinstance(v, unreal.Vector):
            return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]
        if isinstance(v, unreal.Rotator):
            return [round(v.pitch, 3), round(v.yaw, 3), round(v.roll, 3)]
        if isinstance(v, (int, float, bool, str)):
            return v
        return str(v)
    except Exception:
        return default


def audit_map_lighting(map_path):
    res = {"map": map_path, "actors": [], "world_settings": {}}
    if not level_sub.load_level(map_path):
        res["error"] = "failed to load"
        return res
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    ws = world.get_world_settings()
    res["world_settings"] = {
        "default_game_mode": safe_prop(ws, "default_game_mode"),
        "enable_world_bounds_checks": safe_prop(ws, "enable_world_bounds_checks"),
        "kill_z": safe_prop(ws, "kill_z"),
    }
    interesting = (
        unreal.DirectionalLight,
        unreal.SkyLight,
        unreal.SkyAtmosphere,
        unreal.VolumetricCloud,
        unreal.ExponentialHeightFog,
        unreal.PostProcessVolume,
        unreal.AtmosphericFog,
    )
    for a in actors_sub.get_all_level_actors():
        cls = a.get_class().get_name()
        lbl = a.get_actor_label()
        if not (isinstance(a, interesting) or "Sky" in cls or "Cloud" in cls or "Fog" in cls or "PostProcess" in cls or "Light" in cls):
            continue
        entry = {
            "label": lbl,
            "class": cls,
            "loc": safe_prop(a, "actor_location") or [round(a.get_actor_location().x, 1), round(a.get_actor_location().y, 1), round(a.get_actor_location().z, 1)],
            "rot": [round(a.get_actor_rotation().pitch, 2), round(a.get_actor_rotation().yaw, 2), round(a.get_actor_rotation().roll, 2)],
            "props": {},
        }
        if isinstance(a, unreal.DirectionalLight):
            c = a.light_component
            for p in ("intensity", "light_color", "use_temperature", "temperature", "atmosphere_sun_light",
                      "cast_shadows", "cast_volumetric_shadow", "cast_cloud_shadows", "contact_shadow_length",
                      "contact_shadow_length_in_ws", "dynamic_shadow_distance_movable_light",
                      "dynamic_shadow_cascades", "cascade_distribution_exponent", "light_source_angle",
                      "mobility"):
                entry["props"][p] = safe_prop(c, p)
        elif isinstance(a, unreal.SkyLight):
            c = a.light_component
            for p in ("intensity", "light_color", "source_type", "real_time_capture",
                      "lower_hemisphere_is_black", "lower_hemisphere_color", "cast_shadows", "mobility"):
                entry["props"][p] = safe_prop(c, p)
        elif isinstance(a, unreal.SkyAtmosphere):
            c = a.get_component_by_class(unreal.SkyAtmosphereComponent)
            if c:
                for p in ("rayleigh_scattering_scale", "rayleigh_scattering", "rayleigh_exponential_distribution",
                          "mie_scattering_scale", "mie_scattering", "mie_absorption_scale", "mie_anisotropy",
                          "mie_exponential_distribution", "ground_albedo", "aerial_pespective_view_distance_scale",
                          "height_fog_contribution"):
                    entry["props"][p] = safe_prop(c, p)
        elif isinstance(a, unreal.VolumetricCloud):
            c = a.get_component_by_class(unreal.VolumetricCloudComponent)
            if c:
                for p in ("layer_bottom_altitude", "layer_height", "tracing_start_max_distance",
                          "tracing_max_distance", "material", "use_per_sample_atmospheric_light_transmittance"):
                    entry["props"][p] = safe_prop(c, p)
        elif isinstance(a, unreal.ExponentialHeightFog):
            c = a.component
            for p in ("fog_density", "fog_height_falloff", "fog_inscattering_color", "fog_max_opacity",
                      "start_distance", "fog_cutoff_distance", "enable_volumetric_fog",
                      "volumetric_fog_scattering_distribution", "volumetric_fog_albedo",
                      "volumetric_fog_extinction_scale", "volumetric_fog_distance"):
                entry["props"][p] = safe_prop(c, p)
        elif isinstance(a, unreal.PostProcessVolume):
            entry["props"]["unbound"] = safe_prop(a, "unbound")
            entry["props"]["priority"] = safe_prop(a, "priority")
            s = a.get_editor_property("settings")
            for p in ("override_auto_exposure_method", "auto_exposure_method",
                      "override_auto_exposure_min_brightness", "auto_exposure_min_brightness",
                      "override_auto_exposure_max_brightness", "auto_exposure_max_brightness",
                      "override_auto_exposure_bias", "auto_exposure_bias",
                      "override_bloom_intensity", "bloom_intensity",
                      "override_dynamic_global_illumination_method", "dynamic_global_illumination_method",
                      "override_reflection_method", "reflection_method"):
                entry["props"][p] = safe_prop(s, p)
        res["actors"].append(entry)
    return res


def audit_textures():
    tex_paths = [
        "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_D",
        "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_N",
        "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_FineRoad_vgdlejpew_2K_ORDp",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Road_02_A",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Road_02_N",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Road_02_R",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Road_02_AO",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Curb_A",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Curb_N",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Curb_R",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Curb_AO",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Sidewalk_A",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Sidewalk_N",
        "/Game/AutomotiveBridgeScene/Textures/Environment/T_Sidewalk_R",
        "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_D",
        "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_N",
        "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_ConcretePavement_wfxjchj_2K_ORDp",
        "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_D",
        "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_N",
        "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_ConcretePavement_wlrvaf3_2K_ORDp",
        "/Game/Megascans/Decals/White_Road_Line_ve3laelcw/T_White_Road_Line_ve3laelcw_2K_D",
        "/Game/Megascans/Decals/White_Road_Line_ve3laelcw/T_White_Road_Line_ve3laelcw_2K_N",
        "/Game/AutomotiveBridgeScene/Decals/PaintedStreetLine/Textures/T_PaintedLineCracked_N",
        "/Game/AutomotiveBridgeScene/Decals/PaintedStreetLine/Textures/T_PaintedLineCracked_R",
        "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Albedo",
        "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Normal",
        "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Roughness",
        "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Albedo",
        "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Normal",
        "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Roughness",
        "/Game/Megascans_2K/Surface/05_Soil_Clay_pkbdj0/pkbdj_2K_Albedo",
        "/Game/Megascans/Surfaces/Dry_Sand_xflsfcd/T_Dry_Sand_xflsfcd_2K_D",
        "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun/T_Gravel_Ground_vmgmafun_2K_D",
    ]
    out = []
    for p in tex_paths:
        t = unreal.load_asset(p)
        if not t:
            out.append({"path": p, "loaded": False})
            continue
        out.append({
            "path": p,
            "loaded": True,
            "w": t.blueprint_get_size_x(),
            "h": t.blueprint_get_size_y(),
            "srgb": safe_prop(t, "srgb"),
            "compression": safe_prop(t, "compression_settings"),
            "lod_group": safe_prop(t, "lod_group"),
            "max_tex_size": safe_prop(t, "max_texture_size"),
        })
    return out


def audit_materials_and_vehicle():
    out = {}
    cloud_mat = unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst")
    if cloud_mat:
        out["cloud_mat_scalars"] = [str(n) for n in unreal.MaterialEditingLibrary.get_scalar_parameter_names(cloud_mat)]
        out["cloud_mat_vectors"] = [str(n) for n in unreal.MaterialEditingLibrary.get_vector_parameter_names(cloud_mat)]
    car_body = unreal.load_asset("/Game/Vehicles/SportsCar/Materials/MI_SportsCar_Body")
    if car_body:
        out["car_body_scalars"] = [str(n) for n in unreal.MaterialEditingLibrary.get_scalar_parameter_names(car_body)]
        out["car_body_vectors"] = [str(n) for n in unreal.MaterialEditingLibrary.get_vector_parameter_names(car_body)]
    car_lights = unreal.load_asset("/Game/Vehicles/SportsCar/Materials/M_SportsCar_Lights")
    if car_lights:
        out["car_lights_scalars"] = [str(n) for n in unreal.MaterialEditingLibrary.get_scalar_parameter_names(car_lights)]
        out["car_lights_vectors"] = [str(n) for n in unreal.MaterialEditingLibrary.get_vector_parameter_names(car_lights)]
    for wname in ("SportsCar_WheelsFront", "SportsCar_WheelsRear"):
        bp = unreal.load_asset("/Game/VehicleTemplate/Blueprints/SportsCar/" + wname)
        if bp:
            cdo = unreal.get_default_object(bp.generated_class())
            out[wname] = {
                p: safe_prop(cdo, p) for p in (
                    "wheel_radius", "wheel_width", "friction_force_multiplier", "cornering_stiffness",
                    "side_slip_modifier", "slip_threshold", "skid_threshold", "max_brake_torque",
                    "max_hand_brake_torque", "max_steer_angle", "abs_enabled", "traction_control_enabled",
                    "affected_by_brake", "affected_by_handbrake", "affected_by_engine"
                )
            }
    return out


data = {
    "tricity_vehicle_lab": audit_map_lighting("/Game/Tricity_UT/Simulation/Tricity_VehicleLab"),
    "tricity_master": audit_map_lighting("/Game/Tricity_UT/MasterWorld/Tricity_Master"),
    "textures": audit_textures(),
    "materials_and_vehicle": audit_materials_and_vehicle(),
}
OUT.write_text(json.dumps(data, indent=2), encoding="utf-8")
unreal.log("[TricityEnvAudit] WROTE " + str(OUT))

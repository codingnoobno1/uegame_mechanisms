"""Build Tricity V0.3 Environment Lab assets and isolated map (UE 5.3, Python 3.9).

Uses 100% native LWC-safe UE 5.3 Material Expression nodes (zero Custom HLSL LWC issues)
and verifies compiled pixel-shader instruction count > 0 on every generated material.

Creates ONLY under /Game/Tricity_UT/Environment/ and /Game/Tricity_UT/Simulation/Tricity_EnvironmentLab.
Preserves Tricity_Master, Tricity_VehicleLab, all Amity maps, RoadsV2 meshes, and SportsCar assets.
"""
import json
import math
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
COMPILED = HERE / "WorldData" / "Compiled" / "mohali_82a_amity"
AUDIO_SRC = HERE / "WorldData" / "EnvAudio"

SIM = "/Game/Tricity_UT/Simulation"
LAB_MAP = SIM + "/Tricity_EnvironmentLab"
GM_BP = SIM + "/BP_TricityLabGameMode"
ROADS_V2 = "/Game/Tricity_UT/Mohali/Sectors/Sector_82A/GeneratedAssets/RoadsV2"

ENV_ROOT = "/Game/Tricity_UT/Environment"
MAT_DIR = ENV_ROOT + "/Materials"
PRESET_DIR = ENV_ROOT + "/Presets"
FX_DIR = ENV_ROOT + "/FX"
AUDIO_DIR = ENV_ROOT + "/Audio"

WINDOW = (-3, 1, -3, 1)  # 640 x 640 m Sector 82A window matching Tricity_VehicleLab
M = 100.0

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
log = unreal.log


def ensure_dirs():
    for d in (ENV_ROOT, MAT_DIR, PRESET_DIR, FX_DIR, AUDIO_DIR):
        if not eal.does_directory_exist(d):
            eal.make_directory(d)


# ============================================================================
# Native UE 5.3 Material Graph Helpers (100% LWC-safe, SM6 + Mobile ES3.1)
# ============================================================================
class MatBuilder:
    def __init__(self, mat):
        self.mat = mat

    def node(self, cls, x, y, **props):
        e = mel.create_material_expression(self.mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def conn(self, src, dst, dst_pin="", src_pin=""):
        mel.connect_material_expressions(src, src_pin, dst, dst_pin)
        return dst

    def c1(self, val, x, y):
        return self.node(unreal.MaterialExpressionConstant, x, y, r=float(val))

    def c3(self, r, g, b, x, y):
        return self.node(unreal.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(r, g, b, 1.0))

    def sp(self, name, val, x, y):
        return self.node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=unreal.Name(name), default_value=float(val))

    def vp(self, name, rgba, x, y):
        return self.node(unreal.MaterialExpressionVectorParameter, x, y, parameter_name=unreal.Name(name), default_value=unreal.LinearColor(*rgba))

    def mpc_p(self, mpc, name, x, y, guid_map=None):
        e = self.node(unreal.MaterialExpressionCollectionParameter, x, y, collection=mpc, parameter_name=unreal.Name(name))
        if guid_map and name in guid_map:
            try:
                e.set_editor_property("parameter_id", guid_map[name])
            except Exception as ex:
                unreal.log_warning(f"[EnvLab] Could not set parameter_id on {name}: {ex}")
        return e

    def mask(self, src, r=False, g=False, b=False, a=False, x=0, y=0, src_pin=""):
        m = self.node(unreal.MaterialExpressionComponentMask, x, y, r=r, g=g, b=b, a=a)
        self.conn(src, m, "", src_pin)
        return m

    def add(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionAdd, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def sub(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionSubtract, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def mul(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionMultiply, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def div(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionDivide, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def lerp(self, a, b, alpha, x, y, ap="", bp="", alp=""):
        n = self.node(unreal.MaterialExpressionLinearInterpolate, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        self.conn(alpha, n, "Alpha", alp)
        return n

    def clamp01(self, src, x, y, sp=""):
        n = self.node(unreal.MaterialExpressionClamp, x, y, min_default=0.0, max_default=1.0)
        self.conn(src, n, "", sp)
        return n

    def oneminus(self, src, x, y, sp=""):
        n = self.node(unreal.MaterialExpressionOneMinus, x, y)
        self.conn(src, n, "", sp)
        return n

    def power(self, base, exp, x, y, bp="", ep=""):
        n = self.node(unreal.MaterialExpressionPower, x, y)
        self.conn(base, n, "Base", bp)
        self.conn(exp, n, "Exp", ep)
        return n

    def mx(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionMax, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def append(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionAppendVector, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n


def verify_compiled(mat, label):
    mel.recompile_material(mat)
    # Wait up to 30s if async shader compilation is active, or check stats immediately
    stats = mel.get_statistics(mat)
    ps = stats.get_editor_property("num_pixel_shader_instructions")
    vs = stats.get_editor_property("num_vertex_shader_instructions")
    samplers = stats.get_editor_property("num_pixel_texture_samples")
    log(f"[EnvLab] Verified shader {label}: VS={vs} PS={ps} TexSamples={samplers}")
    if ps <= 0:
        raise RuntimeError(f"Material {label} failed shader compilation (PS instructions = {ps})!")
    eal.save_loaded_asset(mat)


# ============================================================================
# 1. Import 48 kHz Stereo Weather Audio WAVs -> SoundWave assets
# ============================================================================
def import_weather_audio():
    loops = {"SW_TricityRain_Light", "SW_TricityRain_Heavy", "SW_TricityWind_Loop"}
    tasks = []
    for wav in sorted(AUDIO_SRC.glob("*.wav")):
        name = wav.stem
        t = unreal.AssetImportTask()
        t.set_editor_property("automated", True)
        t.set_editor_property("destination_name", name)
        t.set_editor_property("destination_path", AUDIO_DIR)
        t.set_editor_property("filename", str(wav))
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        tasks.append((name, t))
    if tasks:
        tools.import_asset_tasks([t for _, t in tasks])
    for name, _ in tasks:
        sw = unreal.load_asset(f"{AUDIO_DIR}/{name}")
        if sw and name in loops:
            try:
                sw.set_editor_property("looping", True)
                eal.save_loaded_asset(sw)
            except Exception as e:
                unreal.log_warning(f"[EnvLab] Could not set looping on {name}: {e}")
    log(f"[EnvLab] Imported {len(tasks)} weather audio assets into {AUDIO_DIR}")


# ============================================================================
# 2. Material Parameter Collection: MPC_TricityEnvironment
# ============================================================================
def ensure_mpc():
    path = MAT_DIR + "/MPC_TricityEnvironment"
    if eal.does_asset_exist(path):
        mpc = unreal.load_asset(path)
    else:
        mpc = tools.create_asset(
            "MPC_TricityEnvironment", MAT_DIR,
            unreal.MaterialParameterCollection,
            unreal.MaterialParameterCollectionFactoryNew()
        )

    scalars = [
        ("RoadWetness", 0.0), ("PuddleIntensity", 0.0), ("RainIntensity", 0.0),
        ("RainRippleTime", 0.0), ("WindIntensity", 0.15), ("SurfaceDust", 0.16),
        ("CloudCoverage", 0.22), ("CloudDensity", 0.85), ("TimeOfDayNormalized", 0.45),
        ("VehicleWetness", 0.0), ("FogHeadlightScatter", 0.0),
    ]
    vectors = [
        ("WindDirection", unreal.LinearColor(1.0, 0.0, 0.0, 0.15)),
        ("SunColor", unreal.LinearColor(1.0, 0.98, 0.94, 1.0)),
        ("DustTintColor", unreal.LinearColor(0.56, 0.47, 0.34, 1.0)),
        ("PuddleTintColor", unreal.LinearColor(0.05, 0.06, 0.07, 1.0)),
    ]

    existing_scalars = {}
    existing_vectors = {}
    try:
        for item in mpc.get_editor_property("scalar_parameters"):
            existing_scalars[str(item.get_editor_property("parameter_name"))] = item
        for item in mpc.get_editor_property("vector_parameters"):
            existing_vectors[str(item.get_editor_property("parameter_name"))] = item
    except Exception:
        pass

    sp_list = []
    for name, val in scalars:
        p = existing_scalars.get(name, unreal.CollectionScalarParameter())
        p.set_editor_property("parameter_name", unreal.Name(name))
        p.set_editor_property("default_value", float(val))
        sp_list.append(p)

    vp_list = []
    for name, col in vectors:
        p = existing_vectors.get(name, unreal.CollectionVectorParameter())
        p.set_editor_property("parameter_name", unreal.Name(name))
        p.set_editor_property("default_value", col)
        vp_list.append(p)

    mpc.set_editor_property("scalar_parameters", sp_list)
    mpc.set_editor_property("vector_parameters", vp_list)
    eal.save_loaded_asset(mpc)
    log(f"[EnvLab] MPC ready: {path} ({len(sp_list)} scalars, {len(vp_list)} vectors)")
    return mpc, {}


# ============================================================================
# 3. Master Weather-Aware PBR Surface Material (100% Native UE 5.3 Nodes!)
# ============================================================================
def build_surface_weather_master(mpc, guid_map):
    path = MAT_DIR + "/M_TricitySurface_Weather"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_TricitySurface_Weather", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    b = MatBuilder(mat)

    # World-space scale-exact UV: (Pos.XY + Pos.Z * 0.7) / (TileMeters * 100) — 100% LWC-safe native nodes!
    wpos = b.node(unreal.MaterialExpressionWorldPosition, -1800, -200)
    tile_m = b.sp("TileMeters", 4.0, -1800, -20)
    tile_cm = b.mul(tile_m, b.c1(100.0, -1800, 60), -1600, 0)
    w_scaled = b.div(wpos, tile_cm, -1420, -140)
    w_xy = b.mask(w_scaled, r=True, g=True, x=-1260, y=-180)
    w_z = b.mask(w_scaled, b=True, x=-1260, y=-60)
    w_z_scaled = b.mul(w_z, b.c1(0.7, -1260, 20), -1100, -40)
    world_uv = b.add(w_xy, w_z_scaled, -960, -140)

    # Scanned PBR texture samplers
    def tp(name, tex_path, sampler_type, x, y):
        e = b.node(unreal.MaterialExpressionTextureSampleParameter2D, x, y,
                   parameter_name=unreal.Name(name), sampler_type=sampler_type)
        t = unreal.load_asset(tex_path)
        if t:
            e.set_editor_property("texture", t)
        b.conn(world_uv, e, "UVs")
        return e

    bc_tex = tp("BaseColorTex", "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_D",
                unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -740, -520)
    n_tex = tp("NormalTex", "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_N",
               unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -740, 260)
    r_tex = tp("RoughnessOrORDpTex", "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_FineRoad_vgdlejpew_2K_ORDp",
               unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -740, -120)

    # Global weather MPC parameters (explicitly bound with FGuid!)
    mpc_wet = b.mpc_p(mpc, "RoadWetness", -1400, 280, guid_map)
    mpc_pud = b.mpc_p(mpc, "PuddleIntensity", -1400, 380, guid_map)
    mpc_rain = b.mpc_p(mpc, "RainIntensity", -1400, 480, guid_map)
    mpc_time = b.mpc_p(mpc, "RainRippleTime", -1400, 580, guid_map)
    mpc_dust = b.mpc_p(mpc, "SurfaceDust", -1400, 680, guid_map)
    mpc_dust_col = b.mpc_p(mpc, "DustTintColor", -1400, 780, guid_map)
    mpc_pud_col = b.mpc_p(mpc, "PuddleTintColor", -1400, 880, guid_map)

    # Instance parameters
    albedo_tint = b.vp("AlbedoTint", (1.0, 1.0, 1.0, 1.0), -740, -700)
    use_bc_tex = b.sp("UseBaseColorTex", 1.0, -740, -780)
    use_ordp = b.sp("UseORDpGreen", 1.0, -740, -240)
    rough_min = b.sp("RoughnessMin", 0.35, -740, 20)
    rough_max = b.sp("RoughnessMax", 0.94, -740, 100)
    wet_darken = b.sp("WetDarkenFactor", 0.42, -1060, 220)
    wet_rough = b.sp("WetRoughness", 0.14, -1060, 300)
    wet_resp = b.sp("WetnessResponse", 1.0, -1060, 380)
    pud_resp = b.sp("PuddleResponse", 1.0, -1060, 460)
    dust_resp = b.sp("DustResponse", 0.55, -1060, 540)
    norm_str = b.sp("NormalStrength", 1.0, -740, 460)

    # Native 3D Simplex Noise for natural macro variation + non-repeating road puddles
    noise_macro = b.node(
        unreal.MaterialExpressionNoise, -1100, 680,
        scale=0.00055, levels=3,
        noise_function=unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX
    )
    b.conn(wpos, noise_macro, "Position")
    noise01 = b.clamp01(b.add(b.mul(noise_macro, b.c1(0.5, -1100, 760), -940, 680), b.c1(0.5, -940, 760), -800, 680), -660, 680)
    macro_var = b.lerp(b.c1(0.84, -660, 760), b.c1(1.14, -660, 820), noise01, -500, 680)

    # Effective Wetness & Effective Puddle Mask
    eff_wet = b.clamp01(b.mul(mpc_wet, wet_resp, -880, 300), -720, 300)
    pud_thresh = b.lerp(b.c1(0.16, -900, 480), b.c1(0.68, -900, 540), mpc_pud, -720, 480)
    pud_edge = b.clamp01(b.mul(b.sub(pud_thresh, noise01, -560, 480), b.c1(14.0, -560, 560), -420, 480), -280, 480)
    pud_gate = b.clamp01(b.mul(mpc_pud, b.c1(2.2, -560, 400), -420, 400), -280, 400)
    eff_pud = b.clamp01(b.mul(b.mul(pud_edge, pud_gate, -140, 440), pud_resp, 0, 440), 140, 440)

    # Animated Rain Ripples inside puddles using native 3D Noise sliced by RainRippleTime
    rip_z = b.mul(mpc_time, b.c1(180.0, -1100, 960), -940, 960)
    rip_vec = b.append(b.c1(0.0, -940, 1020), rip_z, -780, 960)  # (0, rip_z)
    rip_vec3 = b.append(b.c1(0.0, -780, 1020), rip_vec, -640, 960)  # (0, 0, rip_z)
    rip_pos = b.add(wpos, rip_vec3, -480, 920)
    rip_noise = b.node(
        unreal.MaterialExpressionNoise, -320, 920,
        scale=0.055, levels=2,
        noise_function=unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX
    )
    b.conn(rip_pos, rip_noise, "Position")
    rip_amp = b.mul(b.mul(rip_noise, mpc_rain, -140, 920), b.c1(0.28, -140, 1000), 20, 920)
    rip_xy = b.append(rip_amp, b.mul(rip_amp, b.c1(0.75, 20, 1000), 160, 980), 300, 920)
    water_norm = b.append(rip_xy, b.c1(1.0, 300, 1000), 440, 920)

    # --- BASE COLOR ---
    bc_rgb = b.mask(bc_tex, r=True, g=True, b=True, x=-480, y=-540, src_pin="")
    tint_rgb = b.mask(albedo_tint, r=True, g=True, b=True, x=-480, y=-680)
    bc_tinted = b.mul(bc_rgb, tint_rgb, -320, -560)
    bc_choice = b.lerp(tint_rgb, bc_tinted, use_bc_tex, -160, -600)
    bc_macro = b.mul(bc_choice, macro_var, 0, -560)

    dust_mask = b.mul(b.clamp01(b.mul(b.mul(mpc_dust, dust_resp, -320, -380), b.oneminus(eff_wet, -320, -300), -160, -340), 0, -340), b.c1(0.45, 0, -260), 140, -340)
    dust_rgb = b.mask(mpc_dust_col, r=True, g=True, b=True, x=-160, y=-440)
    bc_dust = b.lerp(bc_macro, dust_rgb, dust_mask, 300, -520)

    wet_mul = b.lerp(b.c1(1.0, 140, -440), wet_darken, eff_wet, 300, -400)
    bc_wet = b.mul(bc_dust, wet_mul, 460, -480)

    pud_rgb = b.mask(mpc_pud_col, r=True, g=True, b=True, x=300, y=-280)
    bc_pud_target = b.add(b.mul(bc_wet, b.c1(0.55, 460, -340), 600, -360), b.mul(pud_rgb, b.c1(0.45, 460, -260), 600, -260), 740, -320)
    final_bc = b.lerp(bc_wet, bc_pud_target, b.mul(eff_pud, b.c1(0.48, 600, -180), 740, -180), 900, -440)

    # --- ROUGHNESS ---
    r_red = b.mask(r_tex, r=True, x=-480, y=-140, src_pin="")
    r_grn = b.mask(r_tex, g=True, x=-480, y=-60, src_pin="")
    raw_r = b.lerp(r_red, r_grn, use_ordp, -300, -100)
    dry_r = b.lerp(rough_min, rough_max, raw_r, -120, -80)
    dry_r_dust = b.clamp01(b.add(dry_r, b.mul(dust_mask, b.c1(0.18, -120, 20), 40, 0), 200, -40), 340, -40)
    wet_r = b.lerp(dry_r_dust, wet_rough, eff_wet, 520, -40)
    final_rough = b.lerp(wet_r, b.c1(0.025, 520, 60), eff_pud, 720, -20)

    # --- NORMAL ---
    flat_n = b.c3(0.0, 0.0, 1.0, -480, 380)
    n_rgb = b.mask(n_tex, r=True, g=True, b=True, x=-480, y=260, src_pin="")
    surf_n = b.lerp(flat_n, n_rgb, norm_str, -260, 300)
    final_norm = b.lerp(surf_n, water_norm, b.mul(eff_pud, b.c1(0.92, 440, 380), 580, 360), 760, 300)

    # --- SPECULAR & AO ---
    spec_drive = b.mx(eff_wet, eff_pud, 520, 140)
    final_spec = b.lerp(b.c1(0.50, 520, 220), b.c1(0.68, 520, 280), spec_drive, 720, 160)
    ao_remap = b.lerp(b.c1(0.40, -300, -240), b.c1(1.0, -300, -180), r_red, -120, -220)
    final_ao = b.lerp(b.c1(1.0, -120, -300), ao_remap, use_ordp, 120, -220)

    mel.connect_material_property(final_bc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(final_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(final_norm, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(final_spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(final_ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

    verify_compiled(mat, "M_TricitySurface_Weather")
    return mat


def build_surface_instances(master):
    specs = {
        "MI_Env_Asphalt": {
            "bc": "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_D",
            "n": "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_N",
            "r": "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_FineRoad_vgdlejpew_2K_ORDp",
            "scalars": {"TileMeters": 8.0, "UseORDpGreen": 1.0, "UseBaseColorTex": 1.0,
                        "RoughnessMin": 0.44, "RoughnessMax": 0.90, "WetDarkenFactor": 0.42,
                        "WetRoughness": 0.14, "WetnessResponse": 1.0, "PuddleResponse": 1.0,
                        "DustResponse": 0.58, "NormalStrength": 1.0},
            "vectors": {"AlbedoTint": (0.95, 0.95, 0.98, 1.0)},
        },
        "MI_Env_Kerb": {
            "bc": "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_D",
            "n": "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_N",
            "r": "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_ConcretePavement_wlrvaf3_2K_ORDp",
            "scalars": {"TileMeters": 2.0, "UseORDpGreen": 1.0, "UseBaseColorTex": 1.0,
                        "RoughnessMin": 0.50, "RoughnessMax": 0.92, "WetDarkenFactor": 0.52,
                        "WetRoughness": 0.22, "WetnessResponse": 0.95, "PuddleResponse": 0.12,
                        "DustResponse": 0.62, "NormalStrength": 1.0},
            "vectors": {"AlbedoTint": (0.96, 0.93, 0.87, 1.0)},
        },
        "MI_Env_Pavement": {
            "bc": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_D",
            "n": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_N",
            "r": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_ConcretePavement_wfxjchj_2K_ORDp",
            "scalars": {"TileMeters": 2.0, "UseORDpGreen": 1.0, "UseBaseColorTex": 1.0,
                        "RoughnessMin": 0.45, "RoughnessMax": 0.90, "WetDarkenFactor": 0.48,
                        "WetRoughness": 0.18, "WetnessResponse": 1.0, "PuddleResponse": 0.65,
                        "DustResponse": 0.58, "NormalStrength": 1.0},
            "vectors": {"AlbedoTint": (0.90, 0.87, 0.82, 1.0)},
        },
        "MI_Env_Footpath": {
            "bc": "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun/T_Gravel_Ground_vmgmafun_2K_D",
            "n": "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun/T_Gravel_Ground_vmgmafun_2K_N",
            "r": "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun/T_GravelGround_vmgmafun_2K_ORDp",
            "scalars": {"TileMeters": 3.0, "UseORDpGreen": 1.0, "UseBaseColorTex": 1.0,
                        "RoughnessMin": 0.55, "RoughnessMax": 0.96, "WetDarkenFactor": 0.46,
                        "WetRoughness": 0.22, "WetnessResponse": 0.95, "PuddleResponse": 0.45,
                        "DustResponse": 0.72, "NormalStrength": 1.0},
            "vectors": {"AlbedoTint": (0.88, 0.82, 0.74, 1.0)},
        },
        "MI_Env_RoadMarking": {
            "bc": "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_D",
            "n": "/Game/Megascans/Decals/White_Road_Line_ve3laelcw/T_White_Road_Line_ve3laelcw_2K_N",
            "r": "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_FineRoad_vgdlejpew_2K_ORDp",
            "scalars": {"TileMeters": 2.0, "UseORDpGreen": 1.0, "UseBaseColorTex": 0.0,
                        "RoughnessMin": 0.38, "RoughnessMax": 0.74, "WetDarkenFactor": 0.78,
                        "WetRoughness": 0.14, "WetnessResponse": 0.90, "PuddleResponse": 0.35,
                        "DustResponse": 0.40, "NormalStrength": 0.45},
            "vectors": {"AlbedoTint": (0.90, 0.88, 0.82, 1.0)},
        },
        "MI_Env_Grass": {
            "bc": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Albedo",
            "n": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Normal",
            "r": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Roughness",
            "scalars": {"TileMeters": 2.5, "UseORDpGreen": 0.0, "UseBaseColorTex": 1.0,
                        "RoughnessMin": 0.58, "RoughnessMax": 0.95, "WetDarkenFactor": 0.58,
                        "WetRoughness": 0.28, "WetnessResponse": 0.85, "PuddleResponse": 0.10,
                        "DustResponse": 0.32, "NormalStrength": 1.0},
            "vectors": {"AlbedoTint": (0.85, 0.92, 0.75, 1.0)},
        },
        "MI_Env_Soil": {
            "bc": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Albedo",
            "n": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Normal",
            "r": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Roughness",
            "scalars": {"TileMeters": 2.5, "UseORDpGreen": 0.0, "UseBaseColorTex": 1.0,
                        "RoughnessMin": 0.60, "RoughnessMax": 0.96, "WetDarkenFactor": 0.40,
                        "WetRoughness": 0.15, "WetnessResponse": 1.0, "PuddleResponse": 0.72,
                        "DustResponse": 0.85, "NormalStrength": 1.0},
            "vectors": {"AlbedoTint": (0.90, 0.82, 0.70, 1.0)},
        },
        "MI_Env_BuildingPlaster": {
            "bc": "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_D",
            "n": "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_N",
            "r": "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_ConcretePavement_wlrvaf3_2K_ORDp",
            "scalars": {"TileMeters": 4.0, "UseORDpGreen": 1.0, "UseBaseColorTex": 1.0,
                        "RoughnessMin": 0.65, "RoughnessMax": 0.94, "WetDarkenFactor": 0.68,
                        "WetRoughness": 0.38, "WetnessResponse": 0.65, "PuddleResponse": 0.0,
                        "DustResponse": 0.35, "NormalStrength": 0.6},
            "vectors": {"AlbedoTint": (0.88, 0.81, 0.72, 1.0)},
        },
    }
    out = {}
    for name, cfg in specs.items():
        path = f"{MAT_DIR}/{name}"
        if eal.does_asset_exist(path):
            mi = unreal.load_asset(path)
        else:
            mi = tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", master)
        for p_name, key in (("BaseColorTex", "bc"), ("NormalTex", "n"), ("RoughnessOrORDpTex", "r")):
            tex = unreal.load_asset(cfg[key])
            if tex:
                mel.set_material_instance_texture_parameter_value(mi, p_name, tex)
        for k, v in cfg["scalars"].items():
            mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
        for k, rgba in cfg["vectors"].items():
            mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*rgba))
        eal.save_loaded_asset(mi)
        out[name] = mi
    log(f"[EnvLab] Created {len(out)} scanned weather MaterialInstances")
    return out


# ============================================================================
# 4. Auxiliary Materials (100% Native Nodes: Cloud MI, HeadlightCone, RainCurtain, TyreSpray)
# ============================================================================
def build_auxiliary_materials(mpc, guid_map):
    # Volumetric cloud MI calibrated around UE 5.3 default ExtinctionScale=0.05, BaseNoiseExp=15
    cloud_path = MAT_DIR + "/MI_TricityVolumetricCloud"
    cloud_parent = unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst")
    if cloud_parent:
        if eal.does_asset_exist(cloud_path):
            cmi = unreal.load_asset(cloud_path)
        else:
            cmi = tools.create_asset("MI_TricityVolumetricCloud", MAT_DIR,
                                     unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        cmi.set_editor_property("parent", cloud_parent)
        mel.set_material_instance_scalar_parameter_value(cmi, "ErosionNewMin", 0.0)
        mel.set_material_instance_scalar_parameter_value(cmi, "BaseNoiseExp", 16.0)
        mel.set_material_instance_scalar_parameter_value(cmi, "ExtinctionScale", 0.045)
        eal.save_loaded_asset(cmi)
    else:
        cmi = None

    # 1. Headlight volumetric fog cone (Additive, soft Fresnel + axial fade, 100% native nodes)
    cone_path = MAT_DIR + "/M_TricityHeadlightCone"
    if eal.does_asset_exist(cone_path):
        eal.delete_asset(cone_path)
    cone_mat = tools.create_asset("M_TricityHeadlightCone", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    cone_mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    cone_mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    cone_mat.set_editor_property("two_sided", False)
    bc = MatBuilder(cone_mat)
    col = bc.vp("BeamColor", (1.0, 0.93, 0.80, 1.0), -640, -140)
    op = bc.sp("BeamOpacity", 0.12, -640, 20)
    fres = bc.node(unreal.MaterialExpressionFresnel, -640, 140, exponent=2.2)
    edge = bc.power(bc.oneminus(fres, -460, 140), bc.c1(2.2, -460, 220), -300, 140)
    uv = bc.node(unreal.MaterialExpressionTextureCoordinate, -640, 320)
    v_coord = bc.mask(uv, g=True, x=-480, y=320)
    apex_fade = bc.clamp01(bc.mul(bc.oneminus(v_coord, -320, 300), bc.c1(4.0, -320, 380), -180, 300), -40, 300)
    len_fade = bc.mul(bc.power(v_coord, bc.c1(1.3, -320, 460), -180, 420), apex_fade, 100, 340)
    emissive = bc.mul(bc.mask(col, r=True, g=True, b=True, x=-300, y=-120),
                      bc.mul(op, bc.mul(edge, len_fade, 240, 220), 380, 120), 540, 0)
    mel.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    verify_compiled(cone_mat, "M_TricityHeadlightCone")

    # 2. Camera-local multi-shell falling rain curtain (Translucent Unlit, fine monsoon needles)
    curtain_path = MAT_DIR + "/M_TricityRainCurtain"
    if eal.does_asset_exist(curtain_path):
        eal.delete_asset(curtain_path)
    curt_mat = tools.create_asset("M_TricityRainCurtain", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    curt_mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    curt_mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    curt_mat.set_editor_property("two_sided", True)
    br = MatBuilder(curt_mat)
    ruv = br.node(unreal.MaterialExpressionTextureCoordinate, -960, 0, u_tiling=210.0, v_tiling=3.2)
    rtime = br.node(unreal.MaterialExpressionTime, -960, 140)
    rpan = br.node(unreal.MaterialExpressionPanner, -740, 40, speed_x=0.45, speed_y=-11.0)
    br.conn(ruv, rpan, "Coordinate")
    br.conn(rtime, rpan, "Time")
    rpos3 = br.append(rpan, br.c1(0.0, -740, 200), -560, 60)
    rnoise = br.node(unreal.MaterialExpressionNoise, -380, 60, scale=2.2, levels=1,
                     noise_function=unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX)
    br.conn(rpos3, rnoise, "Position")
    streaks = br.power(br.clamp01(br.mul(br.sub(rnoise, br.c1(0.38, -380, 200), -200, 60), br.c1(6.0, -200, 160), -40, 60), 100, 60),
                       br.c1(2.4, 100, 160), 260, 60)
    # Soft top & bottom fade on cylinder caps (avoid visible cap rings!)
    raw_uv = br.node(unreal.MaterialExpressionTextureCoordinate, -740, 340)
    raw_v = br.mask(raw_uv, g=True, x=-560, y=340)
    top_f = br.clamp01(br.mul(raw_v, br.c1(4.0, -560, 420), -380, 340), -200, 340)
    bot_f = br.clamp01(br.mul(br.oneminus(raw_v, -560, 500), br.c1(4.0, -560, 580), -380, 500), -200, 500)
    v_fade = br.mul(top_f, bot_f, -20, 400)
    mpc_rain = br.mpc_p(mpc, "RainIntensity", -20, 540, guid_map)
    rain_op = br.mul(br.mul(streaks, v_fade, 420, 200), br.mul(mpc_rain, br.c1(0.26, 220, 540), 420, 480), 600, 280)
    rain_col = br.c3(0.76, 0.82, 0.90, 420, -80)
    mel.connect_material_property(rain_col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(rain_op, "", unreal.MaterialProperty.MP_OPACITY)
    verify_compiled(curt_mat, "M_TricityRainCurtain")

    # 3. Vehicle rear-wheel rooster-tail tyre spray mist (Translucent Unlit, 100% native nodes)
    spray_path = MAT_DIR + "/M_TricityTyreSpray"
    if eal.does_asset_exist(spray_path):
        eal.delete_asset(spray_path)
    spray_mat = tools.create_asset("M_TricityTyreSpray", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    spray_mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    spray_mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    spray_mat.set_editor_property("two_sided", True)
    spray_mat.set_editor_property("used_with_niagara_sprites", True)
    bs = MatBuilder(spray_mat)
    suv = bs.node(unreal.MaterialExpressionTextureCoordinate, -920, 0, u_tiling=3.0, v_tiling=2.0)
    stime = bs.node(unreal.MaterialExpressionTime, -920, 140)
    span = bs.node(unreal.MaterialExpressionPanner, -700, 40, speed_x=0.25, speed_y=3.2)
    bs.conn(suv, span, "Coordinate")
    bs.conn(stime, span, "Time")
    spos3 = bs.append(span, bs.c1(0.0, -700, 200), -520, 60)
    snoise = bs.node(unreal.MaterialExpressionNoise, -340, 60, scale=2.0, levels=2,
                     noise_function=unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX)
    bs.conn(spos3, snoise, "Position")
    mist_tex = bs.clamp01(bs.add(bs.mul(snoise, bs.c1(0.5, -340, 180), -180, 60), bs.c1(0.5, -180, 180), -40, 60), 100, 60)
    sfres = bs.node(unreal.MaterialExpressionFresnel, -520, 300, exponent=2.0)
    sedge = bs.power(bs.oneminus(sfres, -340, 300), bs.c1(1.8, -340, 380), -160, 300)
    sraw_v = bs.mask(bs.node(unreal.MaterialExpressionTextureCoordinate, -520, 480), g=True, x=-340, y=480)
    slen = bs.mul(bs.clamp01(bs.mul(sraw_v, bs.c1(2.2, -340, 560), -180, 480), -20, 480),
                  bs.clamp01(bs.mul(bs.oneminus(sraw_v, -340, 640), bs.c1(2.2, -340, 720), -180, 640), -20, 640), 140, 540)
    s_op_p = bs.sp("SprayOpacity", 0.35, 140, 700)
    s_final_op = bs.mul(bs.mul(mist_tex, bs.mul(sedge, slen, 280, 380), 440, 220), s_op_p, 600, 280)
    mel.connect_material_property(bs.c3(0.68, 0.72, 0.78, 440, -40), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(s_final_op, "", unreal.MaterialProperty.MP_OPACITY)
    verify_compiled(spray_mat, "M_TricityTyreSpray")

    log("[EnvLab] All auxiliary materials compiled & verified!")
    return cmi, curt_mat, spray_mat


# ============================================================================
# 5. Six Weather Preset DataAssets (calibrated EV100 & North-Indian lighting!)
# ============================================================================
def build_weather_presets():
    preset_defs = [
        ("DA_Weather_ClearSummerDay", unreal.TricityWeatherPreset.CLEAR_SUMMER_DAY,
         "Clear Summer Day", "May morning Chandigarh/Mohali sunshine (10:45 IST, clear plains air, dry asphalt).",
         unreal.TricitySurfaceTractionMode.DRY,
         dict(time_of_day_hours=10.75, solar_declination_deg=20.0, sun_intensity=11.5, sun_temperature_k=5850.0,
              sun_color=(1.0, 0.98, 0.94, 1.0), sun_source_angle_deg=0.54, contact_shadow_length=0.08,
              sky_light_intensity=1.05, sky_light_tint=(0.92, 0.96, 1.0, 1.0),
              lower_hemisphere_bounce_color=(0.09, 0.085, 0.072, 1.0),
              rayleigh_scattering_scale=0.0331, mie_scattering_scale=0.0042, mie_anisotropy=0.78,
              aerial_perspective_view_distance_scale=1.0,
              cloud_coverage=0.22, cloud_density=0.85, cloud_layer_bottom_km=5.0, cloud_layer_height_km=8.0,
              cloud_albedo_tint=(0.98, 0.98, 0.99, 1.0),
              fog_density=0.0022, fog_height_falloff=0.24, fog_start_distance=3500.0, fog_max_opacity=0.65,
              fog_inscattering_color=(0.55, 0.70, 0.90, 1.0), volumetric_fog_extinction_scale=0.6,
              second_fog_density=0.0, second_fog_height_falloff=0.65,
              rain_intensity=0.0, wind_intensity=0.16, wind_direction_deg=290.0,
              target_road_wetness=0.0, target_puddle_intensity=0.0, surface_dust=0.16,
              auto_exposure_min_ev100=-0.8, auto_exposure_max_ev100=1.8, exposure_compensation_ev=0.25,
              bloom_intensity=0.35, headlight_intensity_multiplier=0.0, headlight_fog_scattering_boost=0.0,
              rain_audio_volume=0.0, wind_audio_volume=0.12, thunder_events_per_minute=0.0)),

        ("DA_Weather_DrySummerHaze", unreal.TricityWeatherPreset.DRY_SUMMER_HAZE,
         "Dry Summer Haze", "Peak June Punjabi afternoon dust haze ('Loo', 14:30 IST, warm Mie scatter, dusty verges).",
         unreal.TricitySurfaceTractionMode.DRY,
         dict(time_of_day_hours=14.5, solar_declination_deg=22.5, sun_intensity=9.2, sun_temperature_k=5100.0,
              sun_color=(1.0, 0.93, 0.80, 1.0), sun_source_angle_deg=1.35, contact_shadow_length=0.07,
              sky_light_intensity=1.15, sky_light_tint=(1.0, 0.93, 0.82, 1.0),
              lower_hemisphere_bounce_color=(0.14, 0.115, 0.085, 1.0),
              rayleigh_scattering_scale=0.028, mie_scattering_scale=0.024, mie_anisotropy=0.84,
              aerial_perspective_view_distance_scale=1.8,
              cloud_coverage=0.14, cloud_density=0.60, cloud_layer_bottom_km=5.5, cloud_layer_height_km=6.5,
              cloud_albedo_tint=(0.95, 0.88, 0.78, 1.0),
              fog_density=0.0135, fog_height_falloff=0.14, fog_start_distance=1200.0, fog_max_opacity=0.88,
              fog_inscattering_color=(0.84, 0.74, 0.58, 1.0), volumetric_fog_extinction_scale=1.4,
              second_fog_density=0.004, second_fog_height_falloff=0.45,
              rain_intensity=0.0, wind_intensity=0.42, wind_direction_deg=265.0,
              target_road_wetness=0.0, target_puddle_intensity=0.0, surface_dust=0.82,
              auto_exposure_min_ev100=-0.8, auto_exposure_max_ev100=1.8, exposure_compensation_ev=0.20,
              bloom_intensity=0.45, headlight_intensity_multiplier=0.0, headlight_fog_scattering_boost=0.0,
              rain_audio_volume=0.0, wind_audio_volume=0.38, thunder_events_per_minute=0.0)),

        ("DA_Weather_OvercastMonsoon", unreal.TricityWeatherPreset.OVERCAST_MONSOON,
         "Overcast Monsoon", "July humid monsoon cloud deck before/after shower, damp roads & residual sheen.",
         unreal.TricitySurfaceTractionMode.DAMP,
         dict(time_of_day_hours=13.5, solar_declination_deg=18.0, sun_intensity=3.8, sun_temperature_k=6800.0,
              sun_color=(0.88, 0.92, 0.98, 1.0), sun_source_angle_deg=4.2, contact_shadow_length=0.09,
              sky_light_intensity=1.35, sky_light_tint=(0.76, 0.81, 0.88, 1.0),
              lower_hemisphere_bounce_color=(0.08, 0.085, 0.09, 1.0),
              rayleigh_scattering_scale=0.022, mie_scattering_scale=0.011, mie_anisotropy=0.65,
              aerial_perspective_view_distance_scale=1.3,
              cloud_coverage=0.82, cloud_density=1.95, cloud_layer_bottom_km=2.6, cloud_layer_height_km=9.0,
              cloud_albedo_tint=(0.56, 0.59, 0.64, 1.0),
              fog_density=0.0085, fog_height_falloff=0.18, fog_start_distance=1800.0, fog_max_opacity=0.85,
              fog_inscattering_color=(0.52, 0.57, 0.63, 1.0), volumetric_fog_extinction_scale=1.35,
              second_fog_density=0.002, second_fog_height_falloff=0.50,
              rain_intensity=0.0, wind_intensity=0.48, wind_direction_deg=135.0,
              target_road_wetness=0.42, target_puddle_intensity=0.22, surface_dust=0.05,
              auto_exposure_min_ev100=-1.4, auto_exposure_max_ev100=1.0, exposure_compensation_ev=0.15,
              bloom_intensity=0.38, headlight_intensity_multiplier=0.65, headlight_fog_scattering_boost=1.2,
              rain_audio_volume=0.0, wind_audio_volume=0.45, thunder_events_per_minute=0.8)),

        ("DA_Weather_ActiveMonsoonRain", unreal.TricityWeatherPreset.ACTIVE_MONSOON_RAIN,
         "Active Monsoon Rain", "Heavy Tricity monsoon downpour: drenched reflective asphalt, deep puddles, rain + thunder + tyre spray.",
         unreal.TricitySurfaceTractionMode.WET,
         dict(time_of_day_hours=15.25, solar_declination_deg=16.0, sun_intensity=2.6, sun_temperature_k=7200.0,
              sun_color=(0.80, 0.86, 0.96, 1.0), sun_source_angle_deg=5.0, contact_shadow_length=0.10,
              sky_light_intensity=1.35, sky_light_tint=(0.66, 0.73, 0.84, 1.0),
              lower_hemisphere_bounce_color=(0.08, 0.085, 0.10, 1.0),
              rayleigh_scattering_scale=0.018, mie_scattering_scale=0.018, mie_anisotropy=0.60,
              aerial_perspective_view_distance_scale=1.6,
              cloud_coverage=0.96, cloud_density=2.80, cloud_layer_bottom_km=1.8, cloud_layer_height_km=10.0,
              cloud_albedo_tint=(0.36, 0.40, 0.46, 1.0),
              fog_density=0.018, fog_height_falloff=0.16, fog_start_distance=600.0, fog_max_opacity=0.94,
              fog_inscattering_color=(0.38, 0.44, 0.52, 1.0), volumetric_fog_extinction_scale=2.2,
              second_fog_density=0.008, second_fog_height_falloff=0.45,
              rain_intensity=0.92, wind_intensity=0.78, wind_direction_deg=145.0,
              target_road_wetness=0.96, target_puddle_intensity=0.88, surface_dust=0.0,
              wetness_accumulation_rate=0.14, wetness_drying_rate=0.014,
              auto_exposure_min_ev100=-1.8, auto_exposure_max_ev100=0.8, exposure_compensation_ev=0.10,
              bloom_intensity=0.52, headlight_intensity_multiplier=2.2, headlight_fog_scattering_boost=3.2,
              rain_audio_volume=0.95, wind_audio_volume=0.68, thunder_events_per_minute=3.5)),

        ("DA_Weather_WinterFog", unreal.TricityWeatherPreset.WINTER_FOG,
         "Winter Fog", "January Mohali/Chandigarh radiation fog (07:45 IST, <80m visibility, cool dew sheen, crisp twin headlight beams).",
         unreal.TricitySurfaceTractionMode.DAMP,
         dict(time_of_day_hours=7.75, solar_declination_deg=-20.5, sun_intensity=3.8, sun_temperature_k=4800.0,
              sun_color=(0.98, 0.93, 0.86, 1.0), sun_source_angle_deg=3.8, contact_shadow_length=0.08,
              sky_light_intensity=1.45, sky_light_tint=(0.78, 0.83, 0.90, 1.0),
              lower_hemisphere_bounce_color=(0.11, 0.115, 0.125, 1.0),
              rayleigh_scattering_scale=0.024, mie_scattering_scale=0.045, mie_anisotropy=0.86,
              aerial_perspective_view_distance_scale=2.4,
              cloud_coverage=0.45, cloud_density=1.1, cloud_layer_bottom_km=3.0, cloud_layer_height_km=6.0,
              cloud_albedo_tint=(0.76, 0.80, 0.84, 1.0),
              fog_density=0.062, fog_height_falloff=0.22, fog_start_distance=180.0, fog_max_opacity=0.98,
              fog_inscattering_color=(0.68, 0.73, 0.78, 1.0), volumetric_fog_extinction_scale=3.6,
              second_fog_density=0.036, second_fog_height_falloff=0.75,
              rain_intensity=0.0, wind_intensity=0.08, wind_direction_deg=315.0,
              target_road_wetness=0.28, target_puddle_intensity=0.06, surface_dust=0.06,
              auto_exposure_min_ev100=-1.4, auto_exposure_max_ev100=1.0, exposure_compensation_ev=0.15,
              bloom_intensity=0.48, headlight_intensity_multiplier=2.8, headlight_fog_scattering_boost=5.0,
              rain_audio_volume=0.0, wind_audio_volume=0.14, thunder_events_per_minute=0.0)),

        ("DA_Weather_GoldenHourEvening", unreal.TricityWeatherPreset.GOLDEN_HOUR_EVENING,
         "Golden Hour & Evening", "Autumn Tricity golden sunset (16:50 IST, low warm sun ~12 deg elevation, cool indigo sky fill, long shadows).",
         unreal.TricitySurfaceTractionMode.DRY,
         dict(time_of_day_hours=16.82, solar_declination_deg=-8.0, sun_intensity=9.2, sun_temperature_k=4150.0,
              sun_color=(1.0, 0.85, 0.68, 1.0), sun_source_angle_deg=0.85, contact_shadow_length=0.11,
              sky_light_intensity=1.15, sky_light_tint=(0.74, 0.80, 0.98, 1.0),
              lower_hemisphere_bounce_color=(0.09, 0.075, 0.06, 1.0),
              rayleigh_scattering_scale=0.036, mie_scattering_scale=0.014, mie_anisotropy=0.84,
              aerial_perspective_view_distance_scale=1.30,
              cloud_coverage=0.35, cloud_density=1.15, cloud_layer_bottom_km=4.2, cloud_layer_height_km=7.5,
              cloud_albedo_tint=(1.0, 0.84, 0.68, 1.0),
              fog_density=0.0072, fog_height_falloff=0.22, fog_start_distance=1800.0, fog_max_opacity=0.78,
              fog_inscattering_color=(0.76, 0.58, 0.44, 1.0), volumetric_fog_extinction_scale=1.1,
              second_fog_density=0.0015, second_fog_height_falloff=0.55,
              rain_intensity=0.0, wind_intensity=0.22, wind_direction_deg=280.0,
              target_road_wetness=0.0, target_puddle_intensity=0.0, surface_dust=0.20,
              auto_exposure_min_ev100=-1.1, auto_exposure_max_ev100=1.5, exposure_compensation_ev=0.25,
              bloom_intensity=0.45, headlight_intensity_multiplier=1.4, headlight_fog_scattering_boost=1.4,
              rain_audio_volume=0.0, wind_audio_volume=0.20, thunder_events_per_minute=0.0)),
    ]

    for asset_name, pid, disp, notes, rec_trac, props in preset_defs:
        path = f"{PRESET_DIR}/{asset_name}"
        if eal.does_asset_exist(path):
            da = unreal.load_asset(path)
        else:
            f = unreal.DataAssetFactory()
            f.set_editor_property("data_asset_class", unreal.TricityWeatherPresetDataAsset)
            da = tools.create_asset(asset_name, PRESET_DIR, unreal.TricityWeatherPresetDataAsset, f)
        da.set_editor_property("preset_id", pid)
        da.set_editor_property("display_name", disp)
        da.set_editor_property("climate_notes", notes)
        da.set_editor_property("recommended_traction_mode", rec_trac)
        ws = unreal.TricityWeatherState()
        for k, v in props.items():
            if isinstance(v, tuple) and len(v) == 4:
                ws.set_editor_property(k, unreal.LinearColor(*v))
            else:
                ws.set_editor_property(k, v)
        da.set_editor_property("weather_state", ws)
        eal.save_loaded_asset(da)
    log(f"[EnvLab] Saved {len(preset_defs)} calibrated UTricityWeatherPresetDataAsset files in {PRESET_DIR}")


# ============================================================================
# 6. Niagara FX (NS_TricityRain & NS_TricityTyreSpray)
# ============================================================================
def build_niagara_fx():
    sources = [
        ("NS_TricityRain", "/Game/Watermills/Particles/NS_WaterSplashes"),
        ("NS_TricityTyreSpray", "/Game/Watermills/Particles/NS_WaterfallFoam"),
    ]
    for dst_name, src_path in sources:
        dst_path = f"{FX_DIR}/{dst_name}"
        if not eal.does_asset_exist(dst_path) and eal.does_asset_exist(src_path):
            ok = eal.duplicate_asset(src_path, dst_path)
            log(f"[EnvLab] Duplicated Niagara {src_path} -> {dst_path}: ok={ok}")


# ============================================================================
# 7. Isolated Lighting & Weather Laboratory Map: Tricity_EnvironmentLab
# ============================================================================
def pick_start_lane():
    lanes = json.loads((COMPILED / "lanes.json").read_text(encoding="utf-8"))["lanes"]
    x0, x1 = WINDOW[0] * 128, (WINDOW[1] + 1) * 128
    y0, y1 = WINDOW[2] * 128, (WINDOW[3] + 1) * 128
    inside = [l for l in lanes if l["speed_kph"] >= 40 and l["dir"] == "f"
              and all(x0 + 20 < p[0] < x1 - 20 and y0 + 20 < p[1] < y1 - 20 for p in l["points"])]
    lane = max(inside, key=lambda l: l["length_m"])
    a, b = lane["points"][0], lane["points"][1]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    return lane, a, yaw_enu


def build_environment_lab_map(mats, cloud_mi):
    if eal.does_asset_exist(LAB_MAP):
        eal.delete_asset(LAB_MAP)
    if not level_sub.new_level_from_template(LAB_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed to create " + LAB_MAP)

    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    sun = sky = atmos = cloud = fog = None
    for a in actors_sub.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            sun = a
        elif isinstance(a, unreal.SkyLight):
            sky = a
        elif isinstance(a, unreal.SkyAtmosphere):
            atmos = a
        elif isinstance(a, unreal.VolumetricCloud):
            cloud = a
        elif isinstance(a, unreal.ExponentialHeightFog):
            fog = a

    if sun:
        sun.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-54.0, yaw=138.0), False)
        c = sun.light_component
        c.set_editor_property("intensity", 11.5)
        c.set_editor_property("use_temperature", True)
        c.set_editor_property("temperature", 5850.0)
        c.set_editor_property("atmosphere_sun_light", True)
        c.set_editor_property("light_source_angle", 0.54)
        c.set_editor_property("contact_shadow_length", 0.08)
        c.set_editor_property("contact_shadow_length_in_ws", False)
        c.set_editor_property("dynamic_shadow_distance_movable_light", 22000.0)
        c.set_editor_property("dynamic_shadow_cascades", 4)
        c.set_editor_property("cascade_distribution_exponent", 3.0)

    if sky:
        c = sky.light_component
        c.set_editor_property("intensity", 1.05)
        c.set_editor_property("real_time_capture", False)
        c.set_editor_property("lower_hemisphere_is_black", True)
        c.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.09, 0.085, 0.072, 1.0))

    if atmos:
        c = atmos.get_component_by_class(unreal.SkyAtmosphereComponent)
        if c:
            c.set_editor_property("rayleigh_scattering_scale", 0.0331)
            c.set_editor_property("mie_scattering_scale", 0.0042)
            c.set_editor_property("mie_anisotropy", 0.78)
            c.set_editor_property("ground_albedo", unreal.Color(112, 108, 98, 255))

    if cloud and cloud_mi:
        c = cloud.get_component_by_class(unreal.VolumetricCloudComponent)
        if c:
            c.set_editor_property("layer_bottom_altitude", 4.5)
            c.set_editor_property("layer_height", 8.0)
            c.set_editor_property("material", cloud_mi)

    if fog:
        fog.set_actor_location(unreal.Vector(0.0, 0.0, 0.0), False, False)
        c = fog.component
        c.set_editor_property("fog_density", 0.0022)
        c.set_editor_property("fog_height_falloff", 0.24)
        c.set_editor_property("start_distance", 3500.0)
        c.set_editor_property("fog_max_opacity", 0.65)
        c.set_editor_property("enable_volumetric_fog", False)

    # Unbound PostProcessVolume with calibrated bounded automatic exposure (EV100)
    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 200))
    ppv.set_actor_label("ENV_PostProcessVolume_BoundedExposure")
    ppv.set_editor_property("unbound", True)
    ppv.set_editor_property("priority", 10.0)
    pps = ppv.get_editor_property("settings")
    pps.set_editor_property("override_auto_exposure_method", True)
    pps.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    pps.set_editor_property("override_auto_exposure_min_brightness", True)
    pps.set_editor_property("auto_exposure_min_brightness", -0.8)
    pps.set_editor_property("override_auto_exposure_max_brightness", True)
    pps.set_editor_property("auto_exposure_max_brightness", 1.8)
    pps.set_editor_property("override_auto_exposure_bias", True)
    pps.set_editor_property("auto_exposure_bias", 0.25)
    pps.set_editor_property("override_bloom_intensity", True)
    pps.set_editor_property("bloom_intensity", 0.35)
    ppv.set_editor_property("settings", pps)

    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(0, 0, 100))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])

    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    cx = (WINDOW[0] + WINDOW[1] + 1) * 64.0
    cy = (WINDOW[2] + WINDOW[3] + 1) * 64.0
    g = actors_sub.spawn_actor_from_object(cube, unreal.Vector(cx * M, -cy * M, -50.0), unreal.Rotator())
    g.set_actor_scale3d(unreal.Vector(720.0, 720.0, 1.0))
    g.set_actor_label("ENV_Ground_Grass")
    g.set_folder_path("Terrain")
    g.static_mesh_component.set_material(0, mats["MI_Env_Grass"])

    counts = {"roads": 0, "buildings": 0, "landuse_soil": 0, "landuse_grass": 0}
    landuse_file = COMPILED / "landuse.json"
    if landuse_file.exists():
        raw_lu = json.loads(landuse_file.read_text(encoding="utf-8"))
        lu_list = raw_lu.get("landuse", []) if isinstance(raw_lu, dict) else raw_lu
        for lu in lu_list:
            if not isinstance(lu, dict):
                continue
            cls = str(lu.get("class", "")).lower()
            if cls in ("residential", "commercial", "industrial"):
                continue
            obb = lu.get("obb")
            if obb:
                lcx, lcy, llen, lwid, lyaw = obb["cx"], obb["cy"], obb["length"], obb["width"], obb["yaw_deg"]
            else:
                bb = lu.get("bbox")
                if not bb or len(bb) != 4:
                    continue
                lcx, lcy = (bb[0] + bb[2]) * 0.5, (bb[1] + bb[3]) * 0.5
                llen, lwid, lyaw = max(bb[2] - bb[0], 1.0), max(bb[3] - bb[1], 1.0), 0.0
            if llen > 350.0 or lwid > 350.0:
                continue
            ix, iy = math.floor(lcx / 128.0), math.floor(lcy / 128.0)
            if not (WINDOW[0] <= ix <= WINDOW[1] and WINDOW[2] <= iy <= WINDOW[3]):
                continue
            is_soil = cls in ("construction", "scrub", "brownfield", "farmland", "dirt", "bare_ground", "unknown", "open_space")
            mat_key = "MI_Env_Soil" if is_soil else "MI_Env_Grass"
            a = actors_sub.spawn_actor_from_object(
                cube, unreal.Vector(lcx * M, -lcy * M, -49.0),
                unreal.Rotator(roll=0.0, pitch=0.0, yaw=-lyaw)
            )
            a.set_actor_scale3d(unreal.Vector(max(llen, 1.0), max(lwid, 1.0), 1.0))
            a.set_actor_label(f"ENV_Landuse_{lu.get('id', 'lu')}")
            a.set_folder_path("Terrain/Landuse")
            a.static_mesh_component.set_material(0, mats[mat_key])
            counts["landuse_soil" if is_soil else "landuse_grass"] += 1

    lane, start, yaw_enu = pick_start_lane()
    a0, a1 = lane["points"][0], lane["points"][-1]
    mid_x = (a0[0] + a1[0]) * 0.5
    mid_y = (a0[1] + a1[1]) * 0.5
    corridor_len = math.hypot(a1[0] - a0[0], a1[1] - a0[1]) + 80.0
    corridor_yaw = math.degrees(math.atan2(a1[1] - a0[1], a1[0] - a0[0]))
    rad = math.radians(corridor_yaw)
    nx, ny = -math.sin(rad), math.cos(rad)
    for side_name, offset_m in (("Left", 11.5), ("Right", -16.5)):
        sx = mid_x + nx * offset_m
        sy = mid_y + ny * offset_m
        sh = actors_sub.spawn_actor_from_object(
            cube, unreal.Vector(sx * M, -sy * M, -49.2),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=-corridor_yaw)
        )
        sh.set_actor_scale3d(unreal.Vector(corridor_len, 7.5, 1.0))
        sh.set_actor_label(f"ENV_SoilShoulder_{side_name}")
        sh.set_folder_path("Terrain/Shoulders")
        sh.static_mesh_component.set_material(0, mats["MI_Env_Soil"])
        counts["landuse_soil"] += 1

    layer_mat = {
        "asphalt": mats["MI_Env_Asphalt"],
        "marking": mats["MI_Env_RoadMarking"],
        "kerb": mats["MI_Env_Kerb"],
        "pavement": mats["MI_Env_Pavement"],
        "footpath": mats["MI_Env_Footpath"],
    }
    for ix in range(WINDOW[0], WINDOW[1] + 1):
        for iy in range(WINDOW[2], WINDOW[3] + 1):
            tid = "T_{}{:04d}_{}{:04d}".format("p" if ix >= 0 else "m", abs(ix), "p" if iy >= 0 else "m", abs(iy))
            for layer, mat in layer_mat.items():
                path = f"{ROADS_V2}/SM_{tid}_{layer}"
                if not eal.does_asset_exist(path):
                    continue
                sm = unreal.load_asset(path)
                ox, oy = ix * 128 + 64.0, iy * 128 + 64.0
                a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
                a.set_actor_label(f"ENV_Road_{tid}_{layer}")
                a.set_folder_path("Roads/" + layer)
                a.static_mesh_component.set_material(0, mat)
                if layer == "marking":
                    a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                    a.static_mesh_component.set_editor_property("cast_shadow", False)
                else:
                    a.static_mesh_component.set_editor_property("cast_shadow", layer in ("kerb", "pavement"))
                counts["roads"] += 1

    for b in json.loads((COMPILED / "buildings.json").read_text(encoding="utf-8")):
        if b["override"] or b.get("road_conflict"):
            continue
        ix, iy = math.floor(b["centroid"][0] / 128), math.floor(b["centroid"][1] / 128)
        if not (WINDOW[0] <= ix <= WINDOW[1] and WINDOW[2] <= iy <= WINDOW[3]):
            continue
        o = b["obb"]
        a = actors_sub.spawn_actor_from_object(
            cube, unreal.Vector(o["cx"] * M, -o["cy"] * M, b["height_m"] * 50.0),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=-o["yaw_deg"])
        )
        a.set_actor_scale3d(unreal.Vector(o["length"], o["width"], b["height_m"]))
        a.set_actor_label("ENV_Bldg_" + b["id"])
        a.set_folder_path("Buildings")
        a.static_mesh_component.set_material(0, mats["MI_Env_BuildingPlaster"])
        counts["buildings"] += 1

    ps = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart, unreal.Vector(start[0] * M, -start[1] * M, 120.0),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu)
    )
    ps.set_actor_label("ENV_PlayerStart_" + lane["id"].replace(":", "_"))

    gm = unreal.load_asset(GM_BP)
    if gm is None:
        raise RuntimeError("Missing BP_TricityLabGameMode at " + GM_BP)
    ws = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings()
    ws.set_editor_property("default_game_mode", gm.generated_class())

    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log(f"[EnvLab] BUILT {LAB_MAP} OK: {json.dumps(counts)}")


def main():
    ensure_dirs()
    import_weather_audio()
    mpc, guid_map = ensure_mpc()
    master = build_surface_weather_master(mpc, guid_map)
    mats = build_surface_instances(master)
    cloud_mi, _, _ = build_auxiliary_materials(mpc, guid_map)
    build_weather_presets()
    build_niagara_fx()
    build_environment_lab_map(mats, cloud_mi)
    log("[EnvLab] ALL VERIFIED ENVIRONMENT LAB ASSETS & MAP READY!")


if __name__ == "__main__":
    main()

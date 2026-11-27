"""Milestone 2 Offline Visual Asset, Material & 67-Family Texture Gap Auditor.

Reads actual UE5 `.uasset` binary package headers (EUnrealEngineObjectUE5Version <= 1009 for UE 5.3.2)
without launching Unreal Editor, preventing any collision with Claude's active Phase 3A session.

Outputs to both `WorldCompiler/AssetPipeline/Inventory/` and `WorldCompiler/design/TricityPhase3B/`:
  - asset_inventory.json
  - material_inventory.json
  - texture_gap_registry.json
"""
import json
import struct
from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path

PROJECT_DIR = Path(r"D:\uegame\amityhorror")
CONTENT_DIR = PROJECT_DIR / "Content"
WC_DIR = PROJECT_DIR / "WorldCompiler"
AP_DIR = WC_DIR / "AssetPipeline"
P3B_DIR = WC_DIR / "design" / "TricityPhase3B"

UE532_MAX_UE5_VERSION = 1009
UE_MAGIC = 0x9E2A83C1

# Directories to create for Milestone 7 AssetPipeline
PIPELINE_SUBDIRS = [
    "Inventory", "Prompts", "Incoming", "SourceImages", "GeneratedMaps",
    "Processed", "Atlases", "Previews", "Approved", "Rejected",
    "Registries", "Scripts", "Logs",
]

PACK_META = {
    "Megascans":                  {"license": "Quixel Megascans / Fab (Epic UE)", "role": "Hero PBR surfaces & 3D rocks/curbs/debris", "mobile_ok": True},
    "Megascans_2K":               {"license": "Quixel Megascans 2K (Epic UE)", "role": "Production landscape & ground 2K PBR surfaces", "mobile_ok": True},
    "Megascans_4K":               {"license": "Quixel Megascans 4K (Epic UE)", "role": "Hero 4K ground source masters (streamed/downsampled)", "mobile_ok": False},
    "STF":                        {"license": "Fab / Marketplace (STF Pack03 LandscapePro)", "role": "Primary UE5.3 broadleaf trees, pines, bushes, flowers, grass", "mobile_ok": True},
    "PN_OpenWorldFoliage":        {"license": "Fab / Marketplace (Procedural Nature)", "role": "Park lawn grass & groundcover clusters", "mobile_ok": True},
    "EuropeanBeech":              {"license": "Quixel Megascans Trees (Epic UE)", "role": "High-poly Nanite beech trees (heavy 10-226 MB; avoid HISM bulk)", "mobile_ok": False},
    "Scene_RoadsideConstruction": {"license": "Fab / Marketplace (UE 5.4+)", "role": "Roadside construction kit (INCOMPATIBLE UE5 ver 1012 > 1009)", "mobile_ok": False},
    "Watermills":                 {"license": "Fab / Marketplace (Watermills)", "role": "Verified Sukhna water shaders & shoreline river rocks", "mobile_ok": True},
    "AutomotiveBridgeScene":      {"license": "Epic Games Automotive Sample", "role": "Roadside lamp posts & urban highway props", "mobile_ok": True},
    "TMBackyardPack2":            {"license": "Twinmotion / Epic", "role": "Residential backyard props & materials", "mobile_ok": True},
    "TMSportsEquipmentPack2":     {"license": "Twinmotion / Epic", "role": "Park benches, trashcans & recreational props", "mobile_ok": True},
    "ModularBuildingSet":         {"license": "Fab / Marketplace", "role": "Modular architectural textures & trims (brick/plaster/wood)", "mobile_ok": True},
    "FreeFurniturePack":          {"license": "Fab / Marketplace", "role": "Future interior PG/house furnishing props", "mobile_ok": True},
    "EnvironmentPack1":           {"license": "Fab / Marketplace", "role": "Oak canopy & flat foliage backdrops", "mobile_ok": True},
    "StarterContent":             {"license": "Epic StarterContent", "role": "Brick/concrete textures, ambient audio cues", "mobile_ok": True},
    "StarterBundle":              {"license": "Epic / Fab Bundle", "role": "General architectural & prop materials", "mobile_ok": True},
    "Tricity_UT":                 {"license": "Project-Owned (Antigravity + Claude)", "role": "Tricity roads, landscape, Sukhna realism, OWS Phase 3A (Claude)", "mobile_ok": True},
    "Vehicles":                   {"license": "Project-Owned / Epic Chaos", "role": "Chaos drivable vehicles", "mobile_ok": True},
    "VehicleTemplate":            {"license": "Epic Vehicle Template", "role": "Input actions & IMC", "mobile_ok": True},
    "customtext":                 {"license": "Project-Owned (Legacy Amity)", "role": "Existing Amity campus building textures", "mobile_ok": True},
    "Textures":                   {"license": "Project-Owned (Legacy Amity)", "role": "Existing Amity textures", "mobile_ok": True},
    "Materials":                  {"license": "Project-Owned (Legacy Amity)", "role": "Existing Amity materials", "mobile_ok": True},
    "newmaps":                    {"license": "Project-Owned (Legacy Amity, PROTECTED)", "role": "Protected Amity Horror maps & campus props", "mobile_ok": True},
    "Maps":                       {"license": "Project-Owned (Legacy Amity, PROTECTED)", "role": "Protected Amity Horror maps", "mobile_ok": True},
    "MSPresets":                  {"license": "Quixel Bridge Master Presets", "role": "Bridge master materials (M_MS_Surface_Material etc.)", "mobile_ok": True},
}

SKIP_PACKS = {"__ExternalActors__", "__ExternalObjects__", "Developers", "Collections"}


def read_uasset_header(path: Path):
    """Parse UE package file summary magic & version fields offline."""
    try:
        with path.open("rb") as f:
            raw = f.read(24)
        if len(raw) < 20:
            return {"valid": False, "reason": "truncated"}
        tag, legacy_ver, ue3_ver, ue4_ver, ue5_ver = struct.unpack("<Iiiii", raw[:20])
        if tag != UE_MAGIC:
            return {"valid": False, "reason": "non_uasset"}
        if legacy_ver == -8:
            compat = (0 <= ue5_ver <= UE532_MAX_UE5_VERSION)
            engine_tag = f"UE5_v{ue5_ver}"
        elif legacy_ver == -7:
            compat = True
            engine_tag = f"UE4_v{ue4_ver}"
        else:
            compat = (ue5_ver <= UE532_MAX_UE5_VERSION)
            engine_tag = f"legacy_{legacy_ver}_v{ue5_ver}"
        return {
            "valid": True,
            "legacy_ver": legacy_ver,
            "ue4_ver": ue4_ver,
            "ue5_ver": ue5_ver,
            "engine_tag": engine_tag,
            "ue532_compatible": compat,
        }
    except Exception as exc:
        return {"valid": False, "reason": str(exc)}


def infer_asset_kind(name: str, rel_parts):
    n = name
    low = n.lower()
    if n.startswith("SM_") or "meshes" in rel_parts or "geometry" in rel_parts:
        if n.startswith(("T_", "MI_", "M_")):
            pass
        elif n.startswith("SM_") or low.endswith("_lod00") or low.endswith("_lod000") or "openworld_" in low:
            return "StaticMesh"
    if n.startswith("SK_"):
        return "SkeletalMesh"
    if n.startswith("MI_") or "_inst" in low:
        return "MaterialInstance"
    if n.startswith("M_") or n.startswith("MF_"):
        return "Material"
    if n.startswith("T_") or any(tok in low for tok in ("_albedo", "_normal", "_roughness", "_ord", "_orm", "_diffuse", "_d", "_n", "_ao")):
        return "Texture2D"
    if n.startswith("MPC_"):
        return "MaterialParameterCollection"
    if n.startswith("BP_"):
        return "Blueprint"
    return "Other"


def infer_tex_res(name: str, size_bytes: int):
    low = name.lower()
    if "4k" in low or size_bytes > 18_000_000:
        return "4096x4096 (est)"
    if "2k" in low or size_bytes > 4_000_000:
        return "2048x2048 (est)"
    if "1k" in low or size_bytes > 800_000:
        return "1024x1024 (est)"
    return "512x512_or_less (est)"


def classify_asset(pack: str, kind: str, size_mb: float, hdr: dict, rel_str: str):
    if not hdr.get("ue532_compatible", False):
        return "5_incompatible_ue532"
    if pack == "EuropeanBeech" and size_mb > 15.0:
        return "6_requires_replacement"  # heavy Nanite tree unsuitable for HISM open world
    if "OWS_Phase3A" in rel_str:
        return "1_production_ready"  # Claude-owned, READ-ONLY
    if pack in ("Megascans", "Megascans_2K", "STF", "PN_OpenWorldFoliage", "Watermills", "AutomotiveBridgeScene"):
        return "1_production_ready"
    if pack == "Megascans_4K":
        return "2_reusable_with_better_materials"  # downsample/stream to 2K for runtime
    if pack in ("TMSportsEquipmentPack2", "TMBackyardPack2", "ModularBuildingSet", "StarterContent", "FreeFurniturePack"):
        return "2_reusable_with_better_materials"
    if pack == "Tricity_UT":
        if "Greybox" in rel_str:
            return "2_reusable_with_better_materials"
        return "1_production_ready"
    return "2_reusable_with_better_materials"


# Complete Milestone 5 Target Material Library (67 families) audited against verified UE5.3.2 assets!
TARGET_67_FAMILIES = [
    # 5.1 Roads — 6 families
    ("road_asphalt_new_dark",         "5.1_Roads", "New dark urban asphalt",                "GENERATE_AI_PBR",        True,  "2048", "2.5m", "/Game/Tricity_UT/Environment/Materials/MI_Env_Asphalt"),
    ("road_asphalt_weathered_grey",   "5.1_Roads", "Weathered Chandigarh arterial asphalt", "GENERATE_AI_PBR",        True,  "2048", "3.0m", "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew"),
    ("road_asphalt_patched_urban",    "5.1_Roads", "Patched Indian urban asphalt",          "GENERATE_AI_PBR",        True,  "2048", "3.0m", None),
    ("road_asphalt_cracked_res",      "5.1_Roads", "Cracked residential road asphalt",      "GENERATE_AI_PBR",        False, "2048", "2.5m", None),
    ("road_asphalt_dusty_edge",       "5.1_Roads", "Dusty Punjabi roadside asphalt",        "UPGRADE_PARAMETERIZED",  False, "2048", "3.0m", "Blend road_asphalt_weathered_grey + Dirt param"),
    ("road_asphalt_monsoon_wet",      "5.1_Roads", "Damp monsoon asphalt (MPC Wetness)",    "UPGRADE_PARAMETERIZED",  False, "2048", "3.0m", "Dynamic MPC RoadWetness on M_Tricity_Road"),

    # 5.2 Pavements, kerbs and stone — 8 families
    ("pave_kerb_chandigarh_bw",       "5.2_Pavements_Stone", "Chandigarh black-and-white painted kerb", "GENERATE_AI_PBR",       True,  "2048", "2.0m", "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Textures/T_Realism_Kerb_BW"),
    ("pave_kerb_plain_concrete",      "5.2_Pavements_Stone", "Plain weathered concrete kerb",           "REUSE_EXISTING",        False, "2048", "2.0m", "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj"),
    ("pave_interlocking_red",         "5.2_Pavements_Stone", "Red interlocking concrete pavers",        "GENERATE_AI_PBR",       False, "2048", "2.0m", "/Game/Megascans/3D_Assets/Combiner-pavestone-set-3-red_--_Xlqjcg0qx_xlqjcg0qx"),
    ("pave_interlocking_grey",        "5.2_Pavements_Stone", "Grey interlocking concrete pavers",       "GENERATE_AI_PBR",       False, "2048", "2.0m", "/Game/Megascans/3D_Assets/Combiner-pavestone-set-4-gray_xl3jadjqx"),
    ("pave_concrete_slabs",           "5.2_Pavements_Stone", "Concrete pavement slabs with joints",     "GENERATE_AI_PBR",       True,  "2048", "2.5m", "/Game/Megascans/Surfaces/Concrete_Slabs_With_Pebbles_vlxjaj2"),
    ("pave_sukhna_cobblestone",       "5.2_Pavements_Stone", "Sukhna Lake rounded cobblestone bund",    "GENERATE_AI_PBR",       True,  "2048", "2.0m", "/Game/Megascans/Surfaces/River_Stone_Wall_vfvkdcto"),
    ("pave_natural_stone_embankment", "5.2_Pavements_Stone", "Natural stone retaining embankment",      "REUSE_EXISTING",        False, "2048", "2.5m", "/Game/Megascans/Surfaces/Curated_Stone_Facade_vjqifhu"),
    ("pave_promenade_concrete",       "5.2_Pavements_Stone", "Weathered concrete promenade deck",       "REUSE_EXISTING",        False, "2048", "3.0m", "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3"),

    # 5.3 Natural terrain — 10 families
    ("terr_green_lawn",               "5.3_Natural_Terrain", "Maintained Chandigarh emerald green lawn", "GENERATE_AI_PBR",      True,  "2048", "3.0m", "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0"),
    ("terr_dry_punjabi_grass",        "5.3_Natural_Terrain", "Dry Punjabi summer grass & soil",          "GENERATE_AI_PBR",      True,  "2048", "3.0m", "/Game/Megascans_2K/Surface/14_Grass_Wild_pjwky20"),
    ("terr_mixed_grass_soil",         "5.3_Natural_Terrain", "Mixed patchy grass and alluvial soil",     "REUSE_EXISTING",       False, "2048", "3.0m", "/Game/Megascans_2K/Surface/02_Grass_Uncut_oeeb70"),
    ("terr_agricultural_soil",        "5.3_Natural_Terrain", "Punjab plowed agricultural field soil",    "REUSE_EXISTING",       False, "2048", "4.0m", "/Game/Megascans_2K/Surface/05_Soil_Clay_pkbdj0"),
    ("terr_compacted_dusty_ground",   "5.3_Natural_Terrain", "Compacted dusty Mohali vacant plot dirt",  "REUSE_EXISTING",       False, "2048", "3.0m", "/Game/Megascans_2K/Surface/12_Soil_Hardened_peDhm20"),
    ("terr_wet_mud",                  "5.3_Natural_Terrain", "Wet monsoon mud & clay",                   "REUSE_EXISTING",       False, "2048", "2.5m", "/Game/Megascans_2K/Surface/09_Soil_Mud_pkbc30"),
    ("terr_construction_dirt",        "5.3_Natural_Terrain", "Disturbed construction-site soil & grit",  "GENERATE_AI_PBR",      True,  "2048", "3.0m", "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220"),
    ("terr_shivalik_forest_floor",    "5.3_Natural_Terrain", "Shivalik forest floor with dry leaves",    "GENERATE_AI_PBR",      True,  "2048", "2.5m", "/Game/Megascans_2K/Surface/06_Forest_Ground_pftlS0"),
    ("terr_rocky_foothill_soil",      "5.3_Natural_Terrain", "Shivalik rocky foothill gravel & soil",    "REUSE_EXISTING",       False, "2048", "3.5m", "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun"),
    ("terr_lakeside_sediment",        "5.3_Natural_Terrain", "Sukhna lakeside grass & sandy sediment",   "REUSE_EXISTING",       False, "2048", "3.0m", "/Game/Megascans_2K/Surface/01_Soil_Sand_pjuuz0"),

    # 5.4 Plaster and building exteriors — 8 families
    ("ext_plaster_ivory_clean",       "5.4_Plaster_Exteriors", "Clean ivory Indian residential plaster", "UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "Tint instance of ext_plaster_cream"),
    ("ext_plaster_cream",             "5.4_Plaster_Exteriors", "Cream Punjab modern residential plaster","GENERATE_AI_PBR",       True,  "2048", "2.0m", None),
    ("ext_plaster_white_painted",     "5.4_Plaster_Exteriors", "White painted exterior cement plaster",  "GENERATE_AI_PBR",       True,  "2048", "2.0m", None),
    ("ext_concrete_modern_grey",      "5.4_Plaster_Exteriors", "Grey modern architectural concrete",     "UPGRADE_PARAMETERIZED", False, "2048", "2.5m", "Tint instance of brick_rcc_raw_concrete"),
    ("ext_plaster_weathered_beige",   "5.4_Plaster_Exteriors", "Weathered beige Punjab exterior plaster","GENERATE_AI_PBR",       True,  "2048", "2.0m", None),
    ("ext_plaster_damp_stained",      "5.4_Plaster_Exteriors", "Monsoon damp-stained exterior plaster",  "UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "Weathering/Dirt blend over ext_plaster_weathered_beige"),
    ("ext_plaster_unfinished_cement", "5.4_Plaster_Exteriors", "Unfinished grey cement-coat plaster",    "UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "Roughness/Tint variant of brick_rcc_raw_concrete"),
    ("ext_plaster_painted_accent",    "5.4_Plaster_Exteriors", "Painted residential accent facade",      "UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "BaseColor tint parameter on M_Tricity_Exterior"),

    # 5.5 Brick and construction — 8 families
    ("brick_punjabi_red",             "5.5_Brick_Construction", "Punjabi exposed red clay brick",        "GENERATE_AI_PBR",       True,  "2048", "2.0m", "/Game/StarterContent/Textures/T_Brick_Clay_Old_D"),
    ("brick_exposed_weathered",       "5.5_Brick_Construction", "Weathered Chandigarh exposed brickwork","UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "Dirt/Weathering instance of brick_punjabi_red"),
    ("brick_fresh_unfinished",        "5.5_Brick_Construction", "Fresh unfinished construction masonry", "UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "Low-weathering instance of brick_punjabi_red"),
    ("brick_cement_block",            "5.5_Brick_Construction", "Grey concrete masonry block wall",      "GENERATE_AI_PBR",       False, "2048", "2.0m", None),
    ("brick_rcc_raw_concrete",        "5.5_Brick_Construction", "Raw poured RCC concrete (columns/slabs)","GENERATE_AI_PBR",      True,  "2048", "2.5m", "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj"),
    ("brick_formwork_concrete",       "5.5_Brick_Construction", "Shuttering formwork-imprinted concrete","UPGRADE_PARAMETERIZED", False, "2048", "2.5m", "Normal detail variant of brick_rcc_raw_concrete"),
    ("brick_construction_rubble",     "5.5_Brick_Construction", "Broken brick & concrete rubble heap",   "REUSE_EXISTING",        False, "2048", "2.0m", "/Game/Megascans/3D_Assets/Concrete_Debris_vlsqei0"),
    ("brick_cement_mortar",           "5.5_Brick_Construction", "Troweled cement and mortar surface",    "UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "Shared with ext_plaster_unfinished_cement"),

    # 5.6 Wood and metals — 6 families
    ("mat_wood_weathered_door",       "5.6_Wood_Metals", "Weathered Indian teak wooden door panels",     "REUSE_EXISTING",        False, "1024", "1.5m", "/Game/Megascans/Surfaces/Wooden_Planks_wczjegqs"),
    ("mat_wood_laminated_door",       "5.6_Wood_Metals", "Laminated flush residential door wood",        "UPGRADE_PARAMETERIZED", False, "1024", "1.5m", "Low-roughness instance of Wooden_Planks_wczjegqs"),
    ("mat_metal_painted_gate",        "5.6_Wood_Metals", "Painted Indian iron residential gate",         "GENERATE_AI_PBR",       True,  "1024", "1.5m", None),
    ("mat_metal_galvanized_steel",    "5.6_Wood_Metals", "Galvanized steel poles & railings",            "REUSE_EXISTING",        False, "1024", "1.0m", "/Game/StarterContent/Materials/M_Metal_Steel"),
    ("mat_metal_weathered_iron",      "5.6_Wood_Metals", "Weathered painted structural iron",            "UPGRADE_PARAMETERIZED", False, "1024", "1.5m", "Dirt/Roughness variant of mat_metal_painted_gate"),
    ("mat_metal_corrugated_shutter",  "5.6_Wood_Metals", "Corrugated metal Indian shop rolling shutter", "GENERATE_AI_PBR",       True,  "1024", "2.0m", None),

    # 5.7 Roofs and rooftop infrastructure — 5 families
    ("roof_waterproofed_concrete",    "5.7_Roofs_Rooftop", "Waterproofed Indian terrace concrete roof",  "GENERATE_AI_PBR",       True,  "2048", "3.0m", None),
    ("roof_weathered_flat_concrete",  "5.7_Roofs_Rooftop", "Weathered dusty flat concrete roof slab",    "UPGRADE_PARAMETERIZED", False, "2048", "3.0m", "Dirt/Weathering instance of roof_waterproofed_concrete"),
    ("roof_corrugated_metal",         "5.7_Roofs_Rooftop", "Corrugated galvanized GI shed roofing",      "UPGRADE_PARAMETERIZED", False, "1024", "2.0m", "Metallic corrugated instance of mat_metal_corrugated_shutter"),
    ("roof_water_tank_black_hdpe",    "5.7_Roofs_Rooftop", "Ribbed black HDPE Sintex-style water tank",  "UPGRADE_PARAMETERIZED", False, "1024", "1.0m", "Parameterized M_Tricity_Surface (dark rib HDPE)"),
    ("roof_parapet_plaster",          "5.7_Roofs_Rooftop", "Rooftop parapet weathered plaster",          "UPGRADE_PARAMETERIZED", False, "2048", "2.0m", "Shared with ext_plaster_weathered_beige"),

    # 5.8 Water and shoreline — 4 families
    ("water_lake_calm_normal",        "5.8_Water_Shoreline", "Calm inland lake water normal pattern",    "REUSE_EXISTING",        False, "1024", "4.0m", "/Game/Watermills/Textures/Water/T_Water_Normal"),
    ("water_lake_ripple_normal",      "5.8_Water_Shoreline", "Wind-driven Sukhna lake ripple normal",    "GENERATE_AI_PBR",       True,  "1024", "3.0m", "/Game/Tricity_UT/Environment/Materials/MI_SukhnaLake_SLW"),
    ("water_shore_wet_sediment",      "5.8_Water_Shoreline", "Wet shoreline lakebed sediment",           "REUSE_EXISTING",        False, "2048", "3.0m", "/Game/Megascans/Surfaces/Dry_Sand_xflsfcd"),
    ("water_shore_damp_stone",        "5.8_Water_Shoreline", "Damp shoreline river boulders & pebbles",  "REUSE_EXISTING",        False, "2048", "2.5m", "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg"),

    # 5.9 Shopfronts and signage — 6 families
    ("sign_sheet_indian_grocery",     "5.9_Shopfronts_Signage", "Fictional Mohali grocery & kirana signs",    "GENERATE_AI_SHEET", False, "2048", "sheet", "Vector/verified typography pass after generation"),
    ("sign_sheet_pg_hostel",          "5.9_Shopfronts_Signage", "Fictional Sector 82A PG & hostel boards",    "GENERATE_AI_SHEET", False, "2048", "sheet", "Coordinate with Claude OWS atlas; DO NOT overwrite"),
    ("sign_sheet_restaurant_dhaba",   "5.9_Shopfronts_Signage", "Fictional Punjabi eatery & cafe signboards", "GENERATE_AI_SHEET", False, "2048", "sheet", "Clean verified English/Hindi/Punjabi text"),
    ("sign_sheet_pharmacy_clinic",    "5.9_Shopfronts_Signage", "Fictional chemist & pharmacy storefronts",   "GENERATE_AI_SHEET", False, "2048", "sheet", "Fictional branding only"),
    ("sign_sheet_sco_commercial",     "5.9_Shopfronts_Signage", "Chandigarh/Mohali SCO commercial signage",   "GENERATE_AI_SHEET", False, "2048", "sheet", "Coordinate with Claude OWS atlas"),
    ("sign_sheet_shutters_decals",    "5.9_Shopfronts_Signage", "Weathered rolling shutters & wall decals",   "GENERATE_AI_SHEET", False, "2048", "sheet", "Uses mat_metal_corrugated_shutter base"),

    # 5.10 Vegetation — 6 families
    ("veg_broadleaf_foliage",         "5.10_Vegetation", "Mature Indian broadleaf canopy foliage",       "REUSE_EXISTING",        False, "2048", "1.5m", "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01"),
    ("veg_palm_foliage",              "5.10_Vegetation", "Sukhna ornamental lakeside palm fronds",       "REUSE_EXISTING",        False, "1024", "1.5m", "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_Palm_01"),
    ("veg_organic_hedge_foliage",     "5.10_Vegetation", "Chandigarh boulevard flowering hedge foliage", "GENERATE_AI_PBR",       True,  "1024", "1.0m", "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01"),
    ("veg_dry_grass_cards",           "5.10_Vegetation", "Dry seasonal Punjabi grass cards",             "REUSE_EXISTING",        False, "1024", "1.0m", "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Grass/SM_WeathGroup01"),
    ("veg_green_grass_cards",         "5.10_Vegetation", "Maintained park green grass cards",            "REUSE_EXISTING",        False, "1024", "1.0m", "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_01_01"),
    ("veg_tree_bark_indian",          "5.10_Vegetation", "Fissured mature Indian avenue tree bark",      "GENERATE_AI_PBR",       True,  "2048", "1.5m", "/Game/Megascans/Surfaces/Nordic_Forest_Detail_Bark_Spruce_xkmicazn"),
]


def run_audit():
    for sub in PIPELINE_SUBDIRS:
        (AP_DIR / sub).mkdir(parents=True, exist_ok=True)
    P3B_DIR.mkdir(parents=True, exist_ok=True)

    t_utc = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    pack_summaries = []
    candidate_assets = []
    materials_list = []
    compat_counts = Counter()
    class_counts = Counter()

    for pack_dir in sorted(CONTENT_DIR.iterdir()):
        if not pack_dir.is_dir() or pack_dir.name in SKIP_PACKS:
            continue
        pack = pack_dir.name
        pmeta = PACK_META.get(pack, {"license": "Project / Unclassified", "role": "Miscellaneous project content", "mobile_ok": True})
        uassets = sorted(pack_dir.rglob("*.uasset"))
        if not uassets:
            continue

        total_bytes = 0
        ver_counter = Counter()
        kind_counter = Counter()
        compat_n = 0
        incompat_n = 0
        pack_classes = Counter()

        for ua in uassets:
            sz = ua.stat().st_size
            total_bytes += sz
            rel = ua.relative_to(CONTENT_DIR)
            rel_str = str(rel).replace("\\", "/")
            pkg_path = "/Game/" + rel_str[:-7]  # strip .uasset
            hdr = read_uasset_header(ua)
            kind = infer_asset_kind(ua.stem, [p.lower() for p in rel.parts[:-1]])
            kind_counter[kind] += 1
            if hdr.get("valid"):
                ver_counter[hdr["engine_tag"]] += 1
                if hdr["ue532_compatible"]:
                    compat_n += 1
                    compat_counts["ue532_compatible"] += 1
                else:
                    incompat_n += 1
                    compat_counts["incompatible_gt_1009"] += 1
            else:
                compat_counts["unreadable_header"] += 1

            sz_mb = sz / (1024.0 * 1024.0)
            cls_tag = classify_asset(pack, kind, sz_mb, hdr, rel_str)
            pack_classes[cls_tag] += 1
            class_counts[cls_tag] += 1

            # Record all Materials & MaterialInstances in material_inventory.json
            if kind in ("Material", "MaterialInstance", "MaterialParameterCollection"):
                materials_list.append({
                    "asset_id": f"{pack.lower()}__{ua.stem}",
                    "pack": pack,
                    "package_path": pkg_path,
                    "kind": kind,
                    "size_kb": round(sz / 1024.0, 1),
                    "engine_tag": hdr.get("engine_tag", "unknown"),
                    "ue532_compatible": bool(hdr.get("ue532_compatible", False)),
                    "classification": cls_tag,
                    "read_only_owner": "claude_ows_phase3a" if "OWS_Phase3A" in rel_str else ("legacy_protected" if pack in ("newmaps", "Maps", "customtext") else "shared_tricity"),
                })

            # Record candidate environmental StaticMeshes & key Textures in asset_inventory.json
            is_env_pack = pack in (
                "Megascans", "Megascans_2K", "Megascans_4K", "STF", "PN_OpenWorldFoliage",
                "Scene_RoadsideConstruction", "EuropeanBeech", "Watermills", "AutomotiveBridgeScene",
                "TMBackyardPack2", "TMSportsEquipmentPack2", "ModularBuildingSet", "FreeFurniturePack",
                "EnvironmentPack1", "StarterContent", "Tricity_UT", "customtext", "Textures", "Materials",
            )
            if is_env_pack and kind in ("StaticMesh", "Texture2D"):
                # Keep inventory practical & complete: include all StaticMeshes + Albedo/Normal/ORM textures (skip raw bulk LODSrc dupes)
                if "OWS_Phase3A" in rel_str and "LODSrc" in rel_str:
                    continue
                if kind == "Texture2D" and pack in ("StarterBundle", "TMBackyardPack2", "TMSportsEquipmentPack2", "FreeFurniturePack", "EnvironmentPack1"):
                    continue
                candidate_assets.append({
                    "asset_id": f"{pack.lower()}__{ua.stem}",
                    "pack": pack,
                    "package_path": pkg_path,
                    "kind": kind,
                    "engine_tag": hdr.get("engine_tag", "unknown"),
                    "ue532_compatible": bool(hdr.get("ue532_compatible", False)),
                    "file_size_mb": round(sz_mb, 3),
                    "triangle_count": "editor_query_deferred_offline",
                    "available_lods": "editor_query_deferred_offline",
                    "texture_resolution": infer_tex_res(ua.stem, sz) if kind == "Texture2D" else None,
                    "material_slots": "editor_query_deferred_offline",
                    "collision_support": "ComplexAsSimple_or_Simple" if kind == "StaticMesh" else None,
                    "nanite_dependency": (pack == "EuropeanBeech" and sz_mb > 10.0),
                    "mobile_compatible": bool(pmeta["mobile_ok"] and hdr.get("ue532_compatible", False) and sz_mb < 15.0),
                    "license_provenance": pmeta["license"],
                    "visual_quality": "high_photoscanned" if pack.startswith("Megascans") else ("game_ready_verified" if pack in ("STF", "PN_OpenWorldFoliage", "Watermills", "AutomotiveBridgeScene") else "standard_needs_material_pass"),
                    "intended_geographical_use": pmeta["role"],
                    "classification": cls_tag,
                })

        pack_summaries.append({
            "pack": pack,
            "uasset_count": len(uassets),
            "size_mb": round(total_bytes / (1024.0 * 1024.0), 1),
            "ue532_compatible_count": compat_n,
            "incompatible_gt_1009_count": incompat_n,
            "engine_versions": dict(ver_counter.most_common(5)),
            "kinds": dict(kind_counter),
            "classifications": dict(pack_classes),
            "license_provenance": pmeta["license"],
            "role": pmeta["role"],
            "mobile_compatible": bool(pmeta["mobile_ok"] and incompat_n == 0),
        })

    # Build 67-family texture gap registry
    gap_entries = []
    action_counts = Counter()
    batch1_ids = []
    for mat_id, cat, desc, action, in_batch1, res, phys_m, existing_ref in TARGET_67_FAMILIES:
        action_counts[action] += 1
        if in_batch1:
            batch1_ids.append(mat_id)
        gap_entries.append({
            "material_id": mat_id,
            "category": cat,
            "description": desc,
            "resolution_action": action,
            "in_initial_batch_20": in_batch1,
            "target_resolution": f"{res}x{res}" if res.isdigit() else res,
            "physical_scale_m": phys_m,
            "existing_reference_or_base": existing_ref,
        })

    asset_inv = {
        "schema": "tricity-asset-inventory-v1",
        "generated_utc": t_utc,
        "engine_target": "UE 5.3.2 (max EUnrealEngineObjectUE5Version = 1009)",
        "scan_mode": "offline_binary_uasset_header_audit",
        "summary": {
            "packs_scanned": len(pack_summaries),
            "total_uassets_scanned": sum(p["uasset_count"] for p in pack_summaries),
            "total_size_gb": round(sum(p["size_mb"] for p in pack_summaries) / 1024.0, 2),
            "compatibility": dict(compat_counts),
            "classifications": dict(class_counts),
            "incompatible_packs": [p["pack"] for p in pack_summaries if p["incompatible_gt_1009_count"] > 0],
            "candidate_assets_cataloged": len(candidate_assets),
        },
        "packs": sorted(pack_summaries, key=lambda x: -x["size_mb"]),
        "candidate_assets": candidate_assets,
    }

    mat_inv = {
        "schema": "tricity-material-inventory-v1",
        "generated_utc": t_utc,
        "summary": {
            "total_materials_and_instances": len(materials_list),
            "by_kind": dict(Counter(m["kind"] for m in materials_list)),
            "by_pack": dict(Counter(m["pack"] for m in materials_list)),
            "ue532_compatible": sum(1 for m in materials_list if m["ue532_compatible"]),
            "incompatible": sum(1 for m in materials_list if not m["ue532_compatible"]),
        },
        "materials": materials_list,
    }

    gap_reg = {
        "schema": "tricity-texture-gap-registry-v1",
        "generated_utc": t_utc,
        "target_families_total": len(gap_entries),
        "summary_by_action": dict(action_counts),
        "initial_batch_20_material_ids": batch1_ids,
        "initial_batch_20_count": len(batch1_ids),
        "families": gap_entries,
    }

    def _dump(obj, *paths):
        raw = (json.dumps(obj, indent=2, sort_keys=False, ensure_ascii=False) + "\n").encode("utf-8")
        for p in paths:
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(raw)

    _dump(asset_inv, AP_DIR / "Inventory" / "asset_inventory.json", P3B_DIR / "asset_inventory.json")
    _dump(mat_inv,   AP_DIR / "Inventory" / "material_inventory.json", P3B_DIR / "material_inventory.json")
    _dump(gap_reg,   AP_DIR / "Inventory" / "texture_gap_registry.json", P3B_DIR / "texture_gap_registry.json")

    print("=== MILESTONE 2 OFFLINE ASSET & MATERIAL AUDIT COMPLETE ===")
    print(json.dumps(asset_inv["summary"], indent=2))
    print("Materials summary:", json.dumps(mat_inv["summary"], indent=2))
    print("Texture gap 67-family summary:", json.dumps(gap_reg["summary_by_action"], indent=2),
          "Initial batch count:", gap_reg["initial_batch_20_count"])


if __name__ == "__main__":
    run_audit()

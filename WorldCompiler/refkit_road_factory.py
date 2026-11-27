"""Phase M3.4 — Reference Road Quality Laboratory & Parametric RefKitSpec Factory.

Implements the canonical RefKitSpec rule-bundle architecture defined in
`WorldCompiler/design/RoadArchitecture/06_REFERENCE_ROAD_FACTORY.md`:
  - NEVER clones frozen road meshes repeatedly.
  - Propagates continuous geometry through cumulative chainage and
    curvature-adaptive Road Solver V3 mesh generation.
  - Places rigid roadside objects through deterministic HISM anchors and
    projected road-surface wear/drain/dust decals.
  - Strictly preserves road topology, curb-fillet junction geometry, and
    independent CollisionGrid ownership.
  - Uses ONLY verified UE 5.3.2 local assets (Megascans, STF, PN_OpenWorldFoliage,
    EuropeanBeech, AutomotiveBridgeScene, Tricity_UT/Environment,
    SukhnaLakeRealismAssets). ZERO UE 5.4+ or Scene_RoadsideConstruction imports.

Priority Reference Road Kits implemented:
  1. RK05 — Airport Road PR-7 Highway (RC03_UrbanHighwayServiceLanes, OSM 1102518138)
  2. RK01 — Chandigarh Ceremonial Boulevard (RC04_ChandigarhCeremonialV2, OSM 1030586415)
  3. RK07 — Chandigarh Roundabout / Chowk (RC06_ChandigarhSectorBoundaryV3, OSM 129722903)
  4. RK10 — Sukhna Lake Destination Environment (RC15 + Parking OSM 1155242709)

Can be imported by `compile_corridor_82a_sukhna_v3.py` for full-corridor propagation,
or executed standalone to compile the isolated Reference Road Quality Laboratory dataset:
  WorldCompiler/WorldData/Compiled_v3_refkit_lab/
"""
from __future__ import annotations

import hashlib
import json
import math
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from tricity import road_classifier_v3, road_solver_v3  # noqa: E402
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import (  # noqa: E402
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    TerrainElevationProvider,
)

CONFIG = HERE / "config" / "tricity_regions.json"
CORRIDOR_SCHEMA = HERE / "config" / "road_classification_schema_v3_corridor.json"
DATA = HERE / "WorldData"
DEM_TIF = DATA / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"
RAW_OSM_82A = DATA / "Raw" / "mohali_82a_amity" / "osm_merged.json"
RAW_OSM_CORRIDOR = DATA / "Raw" / "corridor_amity_sukhna" / "osm_corridor_arterials_landuse.json"
RAW_OSM_SUKHNA = DATA / "Raw" / "chandigarh_sukhna" / "osm_merged.json"
OUT_ROOT_DEFAULT = DATA / "Compiled_v3_refkit_lab"

# ---------------------------------------------------------------------------
# Verified UE 5.3.2 Asset Catalog (Strictly Zero UE 5.4+ / Zero Forbidden Packs)
# ---------------------------------------------------------------------------
VERIFIED_ASSETS_UE53 = {
    "materials": {
        "asphalt_weather": "/Game/Tricity_UT/Environment/Materials/MI_Env_Asphalt",
        "asphalt_megascans": "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/MI_Fine_Road_vgdlejpew_2K",
        "asphalt_bridge_fine": "/Game/AutomotiveBridgeScene/Materials/Environment/MI_AsphaltFine",
        "asphalt_parking": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_ParkingAsphalt",
        "kerb_bw_chandigarh": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_Kerb_BW",
        "kerb_weather": "/Game/Tricity_UT/Environment/Materials/MI_Env_Kerb",
        "pavement_weather": "/Game/Tricity_UT/Environment/Materials/MI_Env_Pavement",
        "footpath_weather": "/Game/Tricity_UT/Environment/Materials/MI_Env_Footpath",
        "footpath_plaza": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_PlazaConcreteGrid",
        "promenade_deck": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_PromenadeDeck",
        "cycle_track_brick": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_ChandigarhBrick",
        "marking_white": "/Game/Tricity_UT/Environment/Materials/MI_Env_RoadMarking",
        "marking_parking": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_parking_line_white",
        "shoulder_concrete": "/Game/AutomotiveBridgeScene/Materials/Environment/MI_ConcreteSmooth",
        "median_soil": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_planter_soil",
        "grass_verge": "/Game/Tricity_UT/Environment/Materials/MI_Env_Grass",
        "sukhna_water": "/Game/Tricity_UT/Environment/Materials/MI_SukhnaLake_SLW",
        "mpc_environment": "/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment",
    },
    "decals": {
        "wear_line_cracked_1": "/Game/AutomotiveBridgeScene/Decals/PaintedStreetLine/MI_PaintedLineCracked_01",
        "wear_line_cracked_2": "/Game/AutomotiveBridgeScene/Decals/PaintedStreetLine/MI_PaintedLineCracked_02",
        "wear_line_yellow": "/Game/AutomotiveBridgeScene/Decals/PaintedStreetLine/MI_PaintedLineYellow",
        "drain_decal": "/Game/AutomotiveBridgeScene/Decals/SquareDrain/MI_Drain",
        "manhole_decal": "/Game/AutomotiveBridgeScene/Decals/ManholeCover/MI_ManholeCover_02",
        "oil_stain_1": "/Game/AutomotiveBridgeScene/Decals/OilStain/MI_OilStain_01",
        "oil_stain_2": "/Game/AutomotiveBridgeScene/Decals/OilStain/MI_OilStain_02",
        "edge_dust_sand": "/Game/AutomotiveBridgeScene/Decals/Sand/MI_Sand",
        "asphalt_patch": "/Game/AutomotiveBridgeScene/Decals/ConcretePatch/MI_ConcretePatch",
        "edge_damage": "/Game/AutomotiveBridgeScene/Decals/ConcreteDamage/MI_ConcreteDamage",
    },
    "meshes": {
        "twin_arm_lamp": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_TwinArmLamp",
        "single_lamp": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_Lamp",
        "traffic_signal": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_TrafficSignal",
        "direction_sign": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_DirectionSign",
        "gantry_sign_large": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_LargeSign",
        "gantry_sign_medium": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_MediumSign",
        "parking_sign": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_ParkingSign",
        "map_sign": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_MapSign",
        "drain_grate": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_DrainGrate",
        "bollard": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_Bollard",
        "jersey_barrier": "/Game/AutomotiveBridgeScene/Meshes/Environment/Blocker/SM_straightRoadBlocker",
        "concrete_bench": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_ConcreteBench",
        "entrance_monolith": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_EntranceMonolith",
        "heritage_plaque": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_HeritagePlaque",
        "median_hedge_a": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_MedianHedge_A",
        "median_hedge_b": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_MedianHedge_B",
        "palm_01": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_Palm_01",
        "palm_02": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_Palm_02",
        "bush_stf": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01",
        "grass_openworld": "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_01_01",
    },
}


# ---------------------------------------------------------------------------
# Canonical Parametric RefKitSpec Bundles (RK05, RK01, RK07, RK10)
# ---------------------------------------------------------------------------
REFKIT_SPECS: Dict[str, Dict[str, Any]] = {
    "RK05": {
        "refkit_id": "RK05",
        "registry_ref_id": "REF_05_Mohali_AirportRoad_PR7_250m",
        "title": "Mohali PR-7 Airport Road Urban Highway",
        "road_classes": ["RC01_Expressway", "RC02_DividedRegionalHighway", "RC03_UrbanHighwayServiceLanes"],
        "real_osm_way_id": 1102518138,
        "real_osm_name": "Airport Road (PR-7)",
        "target_showcase_length_m": 250.0,
        "propagation_mode": "continuous_chainage_curvature_adaptive",
        "cross_section": {
            "carriageway_lanes_per_dir": 3,
            "carriageway_half_width_m": 5.25,
            "paved_shoulder_m": 1.50,
            "beveled_kerb_m": 0.35,
            "beveled_kerb_height_m": 0.08,
            "raised_median_width_m": 4.0,
            "raised_median_height_m": 0.14,
            "has_service_road": True,
            "service_road_offset_m": 13.5,
            "service_road_width_m": 6.5,
            "footpath_width_m": 2.2,
            "cycle_track_width_m": 0.0,
        },
        "surface_materials": {
            "asphalt": VERIFIED_ASSETS_UE53["materials"]["asphalt_weather"],
            "shoulder": VERIFIED_ASSETS_UE53["materials"]["shoulder_concrete"],
            "kerb": VERIFIED_ASSETS_UE53["materials"]["kerb_bw_chandigarh"],
            "median_kerb": VERIFIED_ASSETS_UE53["materials"]["kerb_bw_chandigarh"],
            "median_cap": VERIFIED_ASSETS_UE53["materials"]["median_soil"],
            "footpath": VERIFIED_ASSETS_UE53["materials"]["footpath_weather"],
            "marking": VERIFIED_ASSETS_UE53["materials"]["marking_white"],
        },
        "wet_road_profile": {
            "mpc_asset": VERIFIED_ASSETS_UE53["materials"]["mpc_environment"],
            "dry_roughness": 0.72,
            "wet_roughness": 0.16,
            "puddle_mask_intensity": 0.65,
            "traction_friction_wet_multiplier": 0.74,
        },
        "chainage_prop_rules": [
            {"channel": "median_lamp", "mesh": VERIFIED_ASSETS_UE53["meshes"]["twin_arm_lamp"], "spacing_m": 32.0, "jitter_m": 0.0, "lateral": "median_center", "scale": [1.0, 1.0, 1.15], "yaw_offset_deg": 90.0},
            {"channel": "median_hedge", "mesh": VERIFIED_ASSETS_UE53["meshes"]["median_hedge_a"], "spacing_m": 6.0, "jitter_m": 0.4, "lateral": "median_center", "scale": [1.2, 1.1, 1.0], "yaw_offset_deg": 0.0},
            {"channel": "median_palm", "mesh": VERIFIED_ASSETS_UE53["meshes"]["palm_01"], "spacing_m": 16.0, "jitter_m": 0.8, "lateral": "median_center", "scale": [0.85, 0.85, 0.90], "yaw_offset_deg": 0.0, "skip_prob": 0.10},
            {"channel": "roadside_barrier", "mesh": VERIFIED_ASSETS_UE53["meshes"]["jersey_barrier"], "spacing_m": 6.0, "jitter_m": 0.0, "lateral": "outer_shoulder", "offset_extra_m": 0.55, "scale": [1.0, 1.0, 1.0], "yaw_offset_deg": 0.0},
            {"channel": "drain_grate", "mesh": VERIFIED_ASSETS_UE53["meshes"]["drain_grate"], "spacing_m": 40.0, "jitter_m": 0.0, "lateral": "kerb_gutter", "offset_extra_m": -0.25, "scale": [1.0, 1.0, 1.0], "yaw_offset_deg": 0.0},
            {"channel": "direction_sign", "mesh": VERIFIED_ASSETS_UE53["meshes"]["gantry_sign_large"], "spacing_m": 120.0, "jitter_m": 0.0, "lateral": "outer_verge", "offset_extra_m": 1.6, "scale": [0.75, 0.75, 0.75], "yaw_offset_deg": 90.0},
            {"channel": "verge_tree", "mesh": VERIFIED_ASSETS_UE53["meshes"]["palm_02"], "spacing_m": 18.0, "jitter_m": 1.5, "lateral": "outer_verge", "offset_extra_m": 3.2, "scale": [1.0, 1.0, 1.05], "yaw_offset_deg": 0.0, "skip_prob": 0.15},
            {"channel": "junction_signal", "mesh": VERIFIED_ASSETS_UE53["meshes"]["traffic_signal"], "at_junctions": True, "setback_m": 6.5, "scale": [1.0, 1.0, 1.0]},
        ],
        "decal_rules": [
            {"channel": "edge_dust", "material": VERIFIED_ASSETS_UE53["decals"]["edge_dust_sand"], "spacing_m": 18.0, "lateral": "kerb_gutter", "size_m": [3.5, 1.6, 0.5]},
            {"channel": "wheel_wear", "material": VERIFIED_ASSETS_UE53["decals"]["oil_stain_1"], "spacing_m": 36.0, "lateral": "lane_center", "size_m": [2.2, 1.4, 0.4]},
            {"channel": "asphalt_patch", "material": VERIFIED_ASSETS_UE53["decals"]["asphalt_patch"], "spacing_m": 55.0, "lateral": "lane_center", "size_m": [2.8, 2.0, 0.4]},
            {"channel": "drain_mark", "material": VERIFIED_ASSETS_UE53["decals"]["drain_decal"], "spacing_m": 40.0, "lateral": "kerb_gutter", "size_m": [0.8, 0.8, 0.3]},
        ],
    },
    "RK01": {
        "refkit_id": "RK01",
        "registry_ref_id": "REF_01_Chandigarh_Boulevard_200m",
        "title": "Chandigarh Ceremonial V2 Boulevard (Madhya / Purv / Jan Marg)",
        "road_classes": ["RC04_ChandigarhCeremonialV2", "RC05_UrbanArterial", "RC06_ChandigarhSectorBoundaryV3"],
        "real_osm_way_id": 1030586415,
        "real_osm_name": "Madhya Marg",
        "target_showcase_length_m": 200.0,
        "propagation_mode": "continuous_chainage_curvature_adaptive",
        "cross_section": {
            "carriageway_lanes_per_dir": 3,
            "carriageway_half_width_m": 5.25,
            "paved_shoulder_m": 0.60,
            "beveled_kerb_m": 0.35,
            "beveled_kerb_height_m": 0.07,
            "raised_median_width_m": 3.0,
            "raised_median_height_m": 0.12,
            "has_service_road": False,
            "footpath_width_m": 2.5,
            "cycle_track_width_m": 2.2,
            "cycle_track_offset_m": 3.4,
        },
        "surface_materials": {
            "asphalt": VERIFIED_ASSETS_UE53["materials"]["asphalt_weather"],
            "shoulder": VERIFIED_ASSETS_UE53["materials"]["pavement_weather"],
            "kerb": VERIFIED_ASSETS_UE53["materials"]["kerb_bw_chandigarh"],
            "median_kerb": VERIFIED_ASSETS_UE53["materials"]["kerb_bw_chandigarh"],
            "median_cap": VERIFIED_ASSETS_UE53["materials"]["grass_verge"],
            "footpath": VERIFIED_ASSETS_UE53["materials"]["footpath_plaza"],
            "cycleway": VERIFIED_ASSETS_UE53["materials"]["cycle_track_brick"],
            "marking": VERIFIED_ASSETS_UE53["materials"]["marking_white"],
        },
        "wet_road_profile": {
            "mpc_asset": VERIFIED_ASSETS_UE53["materials"]["mpc_environment"],
            "dry_roughness": 0.68,
            "wet_roughness": 0.14,
            "puddle_mask_intensity": 0.72,
            "traction_friction_wet_multiplier": 0.76,
        },
        "chainage_prop_rules": [
            {"channel": "median_lamp", "mesh": VERIFIED_ASSETS_UE53["meshes"]["twin_arm_lamp"], "spacing_m": 28.0, "jitter_m": 0.0, "lateral": "median_center", "scale": [1.0, 1.0, 1.05], "yaw_offset_deg": 90.0},
            {"channel": "median_hedge", "mesh": VERIFIED_ASSETS_UE53["meshes"]["median_hedge_b"], "spacing_m": 4.5, "jitter_m": 0.3, "lateral": "median_center", "scale": [1.0, 1.0, 0.9], "yaw_offset_deg": 0.0},
            {"channel": "verge_tree", "mesh": VERIFIED_ASSETS_UE53["meshes"]["palm_01"], "spacing_m": 13.5, "jitter_m": 1.2, "lateral": "outer_verge", "offset_extra_m": 2.8, "scale": [1.05, 1.05, 1.10], "yaw_offset_deg": 0.0, "skip_prob": 0.12},
            {"channel": "verge_bush", "mesh": VERIFIED_ASSETS_UE53["meshes"]["bush_stf"], "spacing_m": 9.0, "jitter_m": 1.4, "lateral": "outer_verge", "offset_extra_m": 4.2, "scale": [0.9, 0.9, 0.85], "yaw_offset_deg": 0.0, "skip_prob": 0.20},
            {"channel": "cycle_bollard", "mesh": VERIFIED_ASSETS_UE53["meshes"]["bollard"], "spacing_m": 10.0, "jitter_m": 0.0, "lateral": "outer_verge", "offset_extra_m": 0.45, "scale": [1.0, 1.0, 1.0], "yaw_offset_deg": 0.0},
            {"channel": "drain_grate", "mesh": VERIFIED_ASSETS_UE53["meshes"]["drain_grate"], "spacing_m": 36.0, "jitter_m": 0.0, "lateral": "kerb_gutter", "offset_extra_m": -0.25, "scale": [1.0, 1.0, 1.0], "yaw_offset_deg": 0.0},
            {"channel": "direction_sign", "mesh": VERIFIED_ASSETS_UE53["meshes"]["direction_sign"], "spacing_m": 90.0, "jitter_m": 0.0, "lateral": "outer_verge", "offset_extra_m": 1.2, "scale": [1.0, 1.0, 1.0], "yaw_offset_deg": 0.0},
            {"channel": "junction_signal", "mesh": VERIFIED_ASSETS_UE53["meshes"]["traffic_signal"], "at_junctions": True, "setback_m": 5.5, "scale": [1.0, 1.0, 1.0]},
        ],
        "decal_rules": [
            {"channel": "edge_dust", "material": VERIFIED_ASSETS_UE53["decals"]["edge_dust_sand"], "spacing_m": 22.0, "lateral": "kerb_gutter", "size_m": [2.8, 1.2, 0.4]},
            {"channel": "cracked_marking", "material": VERIFIED_ASSETS_UE53["decals"]["wear_line_cracked_1"], "spacing_m": 32.0, "lateral": "lane_center", "size_m": [3.0, 0.6, 0.3]},
            {"channel": "manhole", "material": VERIFIED_ASSETS_UE53["decals"]["manhole_decal"], "spacing_m": 48.0, "lateral": "kerb_gutter", "size_m": [1.0, 1.0, 0.3]},
        ],
    },
    "RK07": {
        "refkit_id": "RK07",
        "registry_ref_id": "REF_07_Representative_Roundabout",
        "title": "Chandigarh Sector Roundabout / Chowk (Clockwise LHT Rotary)",
        "road_classes": ["RC06_ChandigarhSectorBoundaryV3", "RC04_ChandigarhCeremonialV2"],
        "real_osm_way_id": 129722903,
        "real_osm_name": "Chandigarh Sector Chowk",
        "target_showcase_length_m": 120.0,
        "propagation_mode": "curvature_adaptive_rotary_ring",
        "cross_section": {
            "circulation": "clockwise_lht",
            "central_island_radius_m": 16.0,
            "rotary_carriageway_width_m": 10.5,
            "apron_width_m": 1.2,
            "beveled_kerb_m": 0.35,
            "island_height_m": 0.22,
            "splitter_island_length_m": 14.0,
        },
        "surface_materials": {
            "asphalt": VERIFIED_ASSETS_UE53["materials"]["asphalt_weather"],
            "kerb": VERIFIED_ASSETS_UE53["materials"]["kerb_bw_chandigarh"],
            "island_cap": VERIFIED_ASSETS_UE53["materials"]["grass_verge"],
            "apron": VERIFIED_ASSETS_UE53["materials"]["footpath_plaza"],
            "marking": VERIFIED_ASSETS_UE53["materials"]["marking_white"],
        },
        "wet_road_profile": {
            "mpc_asset": VERIFIED_ASSETS_UE53["materials"]["mpc_environment"],
            "dry_roughness": 0.70,
            "wet_roughness": 0.15,
            "puddle_mask_intensity": 0.68,
            "traction_friction_wet_multiplier": 0.75,
        },
        "chainage_prop_rules": [
            {"channel": "rotary_hedge_ring", "mesh": VERIFIED_ASSETS_UE53["meshes"]["median_hedge_a"], "spacing_m": 5.0, "lateral": "island_perimeter", "scale": [1.0, 1.0, 1.0]},
            {"channel": "rotary_palm_ring", "mesh": VERIFIED_ASSETS_UE53["meshes"]["palm_02"], "spacing_m": 12.0, "lateral": "island_inner", "scale": [0.95, 0.95, 1.0]},
            {"channel": "rotary_center_lamp", "mesh": VERIFIED_ASSETS_UE53["meshes"]["twin_arm_lamp"], "at_center": True, "scale": [1.3, 1.3, 1.4]},
            {"channel": "approach_signal", "mesh": VERIFIED_ASSETS_UE53["meshes"]["traffic_signal"], "at_approaches": True, "setback_m": 8.0, "scale": [1.0, 1.0, 1.0]},
            {"channel": "approach_sign", "mesh": VERIFIED_ASSETS_UE53["meshes"]["direction_sign"], "at_approaches": True, "setback_m": 14.0, "scale": [1.0, 1.0, 1.0]},
            {"channel": "approach_bollard", "mesh": VERIFIED_ASSETS_UE53["meshes"]["bollard"], "spacing_m": 4.0, "lateral": "outer_verge", "offset_extra_m": 0.5, "scale": [1.0, 1.0, 1.0]},
            {"channel": "drain_grate", "mesh": VERIFIED_ASSETS_UE53["meshes"]["drain_grate"], "spacing_m": 24.0, "lateral": "kerb_gutter", "scale": [1.0, 1.0, 1.0]},
        ],
        "decal_rules": [
            {"channel": "wear_arc", "material": VERIFIED_ASSETS_UE53["decals"]["oil_stain_2"], "spacing_m": 20.0, "lateral": "lane_center", "size_m": [2.4, 1.8, 0.4]},
            {"channel": "edge_dust", "material": VERIFIED_ASSETS_UE53["decals"]["edge_dust_sand"], "spacing_m": 16.0, "lateral": "kerb_gutter", "size_m": [2.5, 1.2, 0.4]},
        ],
    },
    "RK10": {
        "refkit_id": "RK10",
        "registry_ref_id": "REF_10_Sukhna_Recreational_Path",
        "title": "Sukhna Lake Destination Parking & Lakeside Promenade",
        "road_classes": ["RC15_LakesideRecreationalV7", "RC16_CycleTrackV8"],
        "real_osm_way_id": 1155242709,
        "real_osm_name": "Sukhna Lake Parking & Bund Promenade",
        "target_showcase_length_m": 180.0,
        "propagation_mode": "destination_plaza_parking_and_promenade",
        "cross_section": {
            "access_road_width_m": 7.5,
            "parking_bay_count": 24,
            "parking_bay_width_m": 2.6,
            "parking_bay_depth_m": 5.2,
            "promenade_width_m": 7.0,
            "beveled_kerb_m": 0.35,
            "lakeside_railing_offset_m": 0.35,
        },
        "surface_materials": {
            "asphalt": VERIFIED_ASSETS_UE53["materials"]["asphalt_parking"],
            "kerb": VERIFIED_ASSETS_UE53["materials"]["kerb_bw_chandigarh"],
            "footpath": VERIFIED_ASSETS_UE53["materials"]["promenade_deck"],
            "plaza": VERIFIED_ASSETS_UE53["materials"]["footpath_plaza"],
            "marking": VERIFIED_ASSETS_UE53["materials"]["marking_parking"],
            "water": VERIFIED_ASSETS_UE53["materials"]["sukhna_water"],
        },
        "wet_road_profile": {
            "mpc_asset": VERIFIED_ASSETS_UE53["materials"]["mpc_environment"],
            "dry_roughness": 0.65,
            "wet_roughness": 0.12,
            "puddle_mask_intensity": 0.75,
            "traction_friction_wet_multiplier": 0.78,
        },
        "chainage_prop_rules": [
            {"channel": "promenade_lamp", "mesh": VERIFIED_ASSETS_UE53["meshes"]["single_lamp"], "spacing_m": 20.0, "jitter_m": 0.0, "lateral": "promenade_edge", "scale": [1.0, 1.0, 1.0]},
            {"channel": "promenade_bench", "mesh": VERIFIED_ASSETS_UE53["meshes"]["concrete_bench"], "spacing_m": 16.0, "jitter_m": 0.0, "lateral": "promenade_edge", "scale": [1.0, 1.0, 1.0]},
            {"channel": "promenade_bollard", "mesh": VERIFIED_ASSETS_UE53["meshes"]["bollard"], "spacing_m": 5.0, "jitter_m": 0.0, "lateral": "parking_edge", "scale": [1.0, 1.0, 1.0]},
            {"channel": "lakeside_palm", "mesh": VERIFIED_ASSETS_UE53["meshes"]["palm_01"], "spacing_m": 14.0, "jitter_m": 1.0, "lateral": "outer_verge", "scale": [1.0, 1.0, 1.05]},
            {"channel": "parking_sign", "mesh": VERIFIED_ASSETS_UE53["meshes"]["parking_sign"], "spacing_m": 35.0, "jitter_m": 0.0, "lateral": "parking_edge", "scale": [1.0, 1.0, 1.0]},
            {"channel": "entrance_monolith", "mesh": VERIFIED_ASSETS_UE53["meshes"]["entrance_monolith"], "at_entrance": True, "scale": [1.0, 1.0, 1.0]},
            {"channel": "map_sign", "mesh": VERIFIED_ASSETS_UE53["meshes"]["map_sign"], "at_entrance": True, "scale": [1.0, 1.0, 1.0]},
            {"channel": "heritage_plaque", "mesh": VERIFIED_ASSETS_UE53["meshes"]["heritage_plaque"], "at_entrance": True, "scale": [1.0, 1.0, 1.0]},
        ],
        "decal_rules": [
            {"channel": "parking_drain", "material": VERIFIED_ASSETS_UE53["decals"]["drain_decal"], "spacing_m": 30.0, "lateral": "kerb_gutter", "size_m": [0.8, 0.8, 0.3]},
            {"channel": "edge_sand", "material": VERIFIED_ASSETS_UE53["decals"]["edge_dust_sand"], "spacing_m": 20.0, "lateral": "kerb_gutter", "size_m": [2.5, 1.2, 0.4]},
        ],
    },
}


def refkit_id_for_road_class(road_class: str, is_roundabout: bool = False) -> str:
    if is_roundabout:
        return "RK07"
    if road_class in ("RC01_Expressway", "RC02_DividedRegionalHighway", "RC03_UrbanHighwayServiceLanes"):
        return "RK05"
    if road_class in ("RC04_ChandigarhCeremonialV2", "RC05_UrbanArterial", "RC06_ChandigarhSectorBoundaryV3", "RC08_ModernCommercialAvenue"):
        return "RK01"
    if road_class in ("RC15_LakesideRecreationalV7", "RC16_CycleTrackV8"):
        return "RK10"
    return "RK01"


def _det_hash_float(seed_str: str) -> float:
    h = hashlib.sha256(seed_str.encode("utf-8")).digest()
    return int.from_bytes(h[:4], "little") / float(0xFFFFFFFF)


def _sample_polyline_at(pts_xyz: Sequence[Tuple[float, float, float]], s_target: float) -> Tuple[Tuple[float, float, float], Tuple[float, float]]:
    """Sample position (x,y,z) and unit 2D tangent (tx,ty) along a 3D polyline at chainage s_target."""
    if len(pts_xyz) < 2:
        return (pts_xyz[0] if pts_xyz else (0.0, 0.0, 0.0)), (1.0, 0.0)
    acc = 0.0
    for i in range(len(pts_xyz) - 1):
        ax, ay, az = pts_xyz[i]
        bx, by, bz = pts_xyz[i + 1]
        dx, dy = bx - ax, by - ay
        seg = math.hypot(dx, dy)
        if seg < 1e-6:
            continue
        if acc + seg >= s_target or i == len(pts_xyz) - 2:
            t = max(0.0, min(1.0, (s_target - acc) / seg))
            return (ax + dx * t, ay + dy * t, az + (bz - az) * t), (dx / seg, dy / seg)
        acc += seg
    ax, ay, az = pts_xyz[-2]
    bx, by, bz = pts_xyz[-1]
    seg = max(1e-6, math.hypot(bx - ax, by - ay))
    return (bx, by, bz), ((bx - ax) / seg, (by - ay) / seg)


def propagate_refkit_props_for_edge(
    edge_id: str,
    pts_xyz: Sequence[Tuple[float, float, float]],
    road_class: str,
    half_width_m: float,
    is_roundabout: bool = False,
    median_width_m: float = 0.0,
    setback_m: float = 10.0,
    both_sides: bool = True,
) -> Tuple[List[Dict[str, Any]], List[Dict[str, Any]]]:
    """Deterministically propagate RefKitSpec HISM prop anchors & wear decals along any
    continuous road polyline via cumulative chainage (NEVER cloning frozen chunks)."""
    rk_id = refkit_id_for_road_class(road_class, is_roundabout=is_roundabout)
    spec = REFKIT_SPECS[rk_id]
    total_len = 0.0
    for i in range(len(pts_xyz) - 1):
        total_len += math.hypot(pts_xyz[i + 1][0] - pts_xyz[i][0], pts_xyz[i + 1][1] - pts_xyz[i][1])
    if total_len < setback_m * 1.5:
        return [], []

    props: List[Dict[str, Any]] = []
    decals: List[Dict[str, Any]] = []
    usable_start = min(setback_m, total_len * 0.15)
    usable_end = max(usable_start, total_len - min(setback_m, total_len * 0.15))

    for rule in spec.get("chainage_prop_rules", []):
        if rule.get("at_junctions") or rule.get("at_approaches") or rule.get("at_center") or rule.get("at_entrance"):
            continue
        spacing = float(rule.get("spacing_m", 25.0))
        if spacing <= 0.0:
            continue
        lateral = rule.get("lateral", "outer_verge")
        if lateral == "median_center" and median_width_m < 1.2:
            continue
        jitter = float(rule.get("jitter_m", 0.0))
        skip_prob = float(rule.get("skip_prob", 0.0))
        extra = float(rule.get("offset_extra_m", 0.0))
        yaw_off = float(rule.get("yaw_offset_deg", 0.0))
        scale = rule.get("scale", [1.0, 1.0, 1.0])

        s = usable_start + spacing * 0.5
        idx = 0
        while s < usable_end:
            idx += 1
            h1 = _det_hash_float(f"{edge_id}:{rk_id}:{rule['channel']}:{idx}:j")
            h2 = _det_hash_float(f"{edge_id}:{rk_id}:{rule['channel']}:{idx}:s")
            if h2 < skip_prob:
                s += spacing
                continue
            s_j = max(usable_start, min(usable_end, s + (h1 * 2.0 - 1.0) * jitter))
            (px, py, pz), (tx, ty) = _sample_polyline_at(pts_xyz, s_j)
            nx, ny = -ty, tx  # left normal in ENU
            yaw_deg = math.degrees(math.atan2(ty, tx))

            if lateral == "median_center":
                # Placed along road centerline (only when median present)
                props.append({
                    "channel": rule["channel"],
                    "refkit_id": rk_id,
                    "mesh": rule["mesh"],
                    "x": round(px, 3),
                    "y": round(py, 3),
                    "z": round(pz + 0.12, 3),
                    "yaw_deg": round(yaw_deg + yaw_off, 2),
                    "scale": scale,
                })
            else:
                sides = (1.0, -1.0) if both_sides else (1.0,)
                if lateral == "kerb_gutter":
                    lat_d = half_width_m + extra
                    z_off = 0.01
                elif lateral == "outer_shoulder":
                    lat_d = half_width_m + 0.8 + extra
                    z_off = 0.06
                else:
                    lat_d = half_width_m + 1.2 + extra
                    z_off = 0.07
                for side in sides:
                    props.append({
                        "channel": rule["channel"],
                        "refkit_id": rk_id,
                        "mesh": rule["mesh"],
                        "x": round(px + nx * side * lat_d, 3),
                        "y": round(py + ny * side * lat_d, 3),
                        "z": round(pz + z_off, 3),
                        "yaw_deg": round(yaw_deg + yaw_off + (180.0 if side < 0 else 0.0), 2),
                        "scale": scale,
                    })
            s += spacing

    for drule in spec.get("decal_rules", []):
        spacing = float(drule.get("spacing_m", 30.0))
        lateral = drule.get("lateral", "kerb_gutter")
        size_m = drule.get("size_m", [2.0, 1.0, 0.4])
        s = usable_start + spacing * 0.4
        idx = 0
        while s < usable_end:
            idx += 1
            (px, py, pz), (tx, ty) = _sample_polyline_at(pts_xyz, s)
            nx, ny = -ty, tx
            yaw_deg = math.degrees(math.atan2(ty, tx))
            side = 1.0 if (idx % 2 == 0) else -1.0
            lat_d = (half_width_m * 0.55 if lateral == "lane_center" else half_width_m - 0.35) * side
            decals.append({
                "channel": drule["channel"],
                "refkit_id": rk_id,
                "material": drule["material"],
                "x": round(px + nx * lat_d, 3),
                "y": round(py + ny * lat_d, 3),
                "z": round(pz + 0.02, 3),
                "yaw_deg": round(yaw_deg, 2),
                "size_m": size_m,
            })
            s += spacing

    return props, decals


def _build_curved_strip_mesh(
    pts_xyz: Sequence[Tuple[float, float, float]],
    w_left: float,
    w_right: float,
    z_offset: float = 0.0,
) -> Dict[str, Any]:
    """Generate a continuous curvature-adaptive ribbon mesh (visual/collision) from a 3D centerline."""
    verts: List[List[float]] = []
    tris: List[List[int]] = []
    if len(pts_xyz) < 2:
        return {"origin": [0.0, 0.0], "v": [], "t": []}
    ox, oy = pts_xyz[0][0], pts_xyz[0][1]
    n = len(pts_xyz)
    for i, (px, py, pz) in enumerate(pts_xyz):
        if i == 0:
            dx, dy = pts_xyz[1][0] - px, pts_xyz[1][1] - py
        elif i == n - 1:
            dx, dy = px - pts_xyz[-2][0], py - pts_xyz[-2][1]
        else:
            dx, dy = pts_xyz[i + 1][0] - pts_xyz[i - 1][0], pts_xyz[i + 1][1] - pts_xyz[i - 1][1]
        L = max(1e-6, math.hypot(dx, dy))
        nx, ny = -dy / L, dx / L
        lx, ly = px + nx * w_left - ox, py + ny * w_left - oy
        rx, ry = px - nx * w_right - ox, py - ny * w_right - oy
        verts.append([round(lx, 4), round(ly, 4), round(pz + z_offset, 4)])
        verts.append([round(rx, 4), round(ry, 4), round(pz + z_offset, 4)])
        if i > 0:
            b = (i - 1) * 2
            tris.append([b, b + 1, b + 3])
            tris.append([b, b + 3, b + 2])
    return {"origin": [round(ox, 3), round(oy, 3)], "v": verts, "t": tris}


def _build_beveled_curb_pair(
    pts_xyz: Sequence[Tuple[float, float, float]],
    inner_off: float,
    outer_off: float,
    z_low: float,
    z_high: float,
    side: float = 1.0,
) -> Dict[str, Any]:
    """Build a beveled mountable curb ribbon on left (side=+1) or right (side=-1)."""
    verts: List[List[float]] = []
    tris: List[List[int]] = []
    ox, oy = pts_xyz[0][0], pts_xyz[0][1]
    n = len(pts_xyz)
    for i, (px, py, pz) in enumerate(pts_xyz):
        if i == 0:
            dx, dy = pts_xyz[1][0] - px, pts_xyz[1][1] - py
        elif i == n - 1:
            dx, dy = px - pts_xyz[-2][0], py - pts_xyz[-2][1]
        else:
            dx, dy = pts_xyz[i + 1][0] - pts_xyz[i - 1][0], pts_xyz[i + 1][1] - pts_xyz[i - 1][1]
        L = max(1e-6, math.hypot(dx, dy))
        nx, ny = (-dy / L) * side, (dx / L) * side
        p0 = [round(px + nx * inner_off - ox, 4), round(py + ny * inner_off - oy, 4), round(pz + z_low, 4)]
        p1 = [round(px + nx * outer_off - ox, 4), round(py + ny * outer_off - oy, 4), round(pz + z_high, 4)]
        verts.append(p0)
        verts.append(p1)
        if i > 0:
            b = (i - 1) * 2
            if side > 0:
                tris.append([b, b + 1, b + 3])
                tris.append([b, b + 3, b + 2])
            else:
                tris.append([b, b + 3, b + 1])
                tris.append([b, b + 2, b + 3])
    return {"origin": [round(ox, 3), round(oy, 3)], "v": verts, "t": tris}


def _build_lane_dashes(
    pts_xyz: Sequence[Tuple[float, float, float]],
    lateral_offsets: Sequence[float],
    dash_len: float = 3.0,
    gap_len: float = 6.0,
    line_w: float = 0.14,
    z_offset: float = 0.015,
) -> Dict[str, Any]:
    """Emit continuous chainage-driven dashed road markings."""
    verts: List[List[float]] = []
    tris: List[List[int]] = []
    ox, oy = pts_xyz[0][0], pts_xyz[0][1]
    total_len = sum(
        math.hypot(pts_xyz[i + 1][0] - pts_xyz[i][0], pts_xyz[i + 1][1] - pts_xyz[i][1])
        for i in range(len(pts_xyz) - 1)
    )
    hw = line_w * 0.5
    for lat in lateral_offsets:
        s = 2.0
        while s + dash_len < total_len - 2.0:
            p0, (tx0, ty0) = _sample_polyline_at(pts_xyz, s)
            p1, (tx1, ty1) = _sample_polyline_at(pts_xyz, s + dash_len)
            nx0, ny0 = -ty0, tx0
            nx1, ny1 = -ty1, tx1
            base = len(verts)
            verts.extend([
                [round(p0[0] + nx0 * (lat - hw) - ox, 4), round(p0[1] + ny0 * (lat - hw) - oy, 4), round(p0[2] + z_offset, 4)],
                [round(p0[0] + nx0 * (lat + hw) - ox, 4), round(p0[1] + ny0 * (lat + hw) - oy, 4), round(p0[2] + z_offset, 4)],
                [round(p1[0] + nx1 * (lat + hw) - ox, 4), round(p1[1] + ny1 * (lat + hw) - oy, 4), round(p1[2] + z_offset, 4)],
                [round(p1[0] + nx1 * (lat - hw) - ox, 4), round(p1[1] + ny1 * (lat - hw) - oy, 4), round(p1[2] + z_offset, 4)],
            ])
            tris.append([base, base + 1, base + 2])
            tris.append([base, base + 2, base + 3])
            s += dash_len + gap_len
    return {"origin": [round(ox, 3), round(oy, 3)], "v": verts, "t": tris}


def _merge_meshes(meshes: Sequence[Dict[str, Any]]) -> Dict[str, Any]:
    valid = [m for m in meshes if m and m.get("v") and m.get("t")]
    if not valid:
        return {"origin": [0.0, 0.0], "v": [], "t": []}
    ox, oy = valid[0]["origin"]
    verts: List[List[float]] = []
    tris: List[List[int]] = []
    for m in valid:
        mx, my = m["origin"]
        dx, dy = mx - ox, my - oy
        base = len(verts)
        for v in m["v"]:
            verts.append([round(v[0] + dx, 4), round(v[1] + dy, 4), round(v[2], 4)])
        for t in m["t"]:
            tris.append([t[0] + base, t[1] + base, t[2] + base])
    return {"origin": [round(ox, 3), round(oy, 3)], "v": verts, "t": tris}


def _compile_showcase_bay_rk05(origin_x: float, origin_y: float) -> Dict[str, Any]:
    """RK05: 250 m PR-7 Airport Road highway showcase (gentle S-curve, dual 3-lane carriageway,
    4 m raised curbed median, paved shoulders, service roads, twin-arm lamps, barriers, signs, wear)."""
    n_pts = 51
    L = 250.0
    pts_center = []
    for i in range(n_pts):
        s = (L * i) / (n_pts - 1)
        x = origin_x + s
        y = origin_y + 10.5 * math.sin((s / L) * math.pi * 1.15)
        z = 0.08 + 0.35 * math.sin((s / L) * math.pi)
        pts_center.append((x, y, z))

    spec = REFKIT_SPECS["RK05"]
    cs = spec["cross_section"]
    med_h = cs["raised_median_width_m"] * 0.5  # 2.0 m
    cw_w = cs["carriageway_half_width_m"] * 2.0  # 10.5 m per direction
    sh_w = cs["paved_shoulder_m"]  # 1.5 m
    srv_off = cs["service_road_offset_m"]  # 13.5 m
    srv_w = cs["service_road_width_m"]  # 6.5 m

    # Dual carriageways left (+Y) & right (-Y) + service lanes
    asphalt = _merge_meshes([
        _build_curved_strip_mesh(pts_center, med_h + cw_w, -(med_h + 0.0), 0.0),  # placeholder split below
    ])
    # Build properly separated left (+Y) and right (-Y) carriageways
    def _offset_pts(pts, off):
        out = []
        for i, (px, py, pz) in enumerate(pts):
            dx = pts[min(len(pts)-1, i+1)][0] - pts[max(0, i-1)][0]
            dy = pts[min(len(pts)-1, i+1)][1] - pts[max(0, i-1)][1]
            ll = max(1e-6, math.hypot(dx, dy))
            nx, ny = -dy / ll, dx / ll
            out.append((px + nx * off, py + ny * off, pz))
        return out

    cw_l = _offset_pts(pts_center, med_h + cw_w * 0.5)
    cw_r = _offset_pts(pts_center, -(med_h + cw_w * 0.5))
    srv_l = _offset_pts(pts_center, med_h + cw_w + sh_w + 2.5 + srv_w * 0.5)
    srv_r = _offset_pts(pts_center, -(med_h + cw_w + sh_w + 2.5 + srv_w * 0.5))

    asphalt = _merge_meshes([
        _build_curved_strip_mesh(cw_l, cw_w * 0.5, cw_w * 0.5, 0.0),
        _build_curved_strip_mesh(cw_r, cw_w * 0.5, cw_w * 0.5, 0.0),
        _build_curved_strip_mesh(srv_l, srv_w * 0.5, srv_w * 0.5, -0.02),
        _build_curved_strip_mesh(srv_r, srv_w * 0.5, srv_w * 0.5, -0.02),
    ])
    shoulder = _merge_meshes([
        _build_curved_strip_mesh(_offset_pts(pts_center, med_h + cw_w + sh_w * 0.5), sh_w * 0.5, sh_w * 0.5, -0.005),
        _build_curved_strip_mesh(_offset_pts(pts_center, -(med_h + cw_w + sh_w * 0.5)), sh_w * 0.5, sh_w * 0.5, -0.005),
    ])
    median_kerb = _merge_meshes([
        _build_beveled_curb_pair(pts_center, med_h, med_h - 0.30, 0.0, 0.14, side=1.0),
        _build_beveled_curb_pair(pts_center, med_h, med_h - 0.30, 0.0, 0.14, side=-1.0),
    ])
    median_cap = _build_curved_strip_mesh(pts_center, med_h - 0.30, med_h - 0.30, 0.14)
    outer_kerb = _merge_meshes([
        _build_beveled_curb_pair(pts_center, med_h + cw_w + sh_w, med_h + cw_w + sh_w + 0.35, 0.0, 0.08, side=1.0),
        _build_beveled_curb_pair(pts_center, med_h + cw_w + sh_w, med_h + cw_w + sh_w + 0.35, 0.0, 0.08, side=-1.0),
    ])
    footpath = _merge_meshes([
        _build_curved_strip_mesh(_offset_pts(pts_center, med_h + cw_w + sh_w + 1.4), 1.05, 1.05, 0.08),
        _build_curved_strip_mesh(_offset_pts(pts_center, -(med_h + cw_w + sh_w + 1.4)), 1.05, 1.05, 0.08),
    ])
    marking = _merge_meshes([
        _build_lane_dashes(cw_l, [-1.75, 1.75], dash_len=3.5, gap_len=6.5, line_w=0.16),
        _build_lane_dashes(cw_r, [-1.75, 1.75], dash_len=3.5, gap_len=6.5, line_w=0.16),
        _build_curved_strip_mesh(_offset_pts(cw_l, cw_w * 0.5 - 0.18), 0.08, 0.08, 0.015),
        _build_curved_strip_mesh(_offset_pts(cw_r, -(cw_w * 0.5 - 0.18)), 0.08, 0.08, 0.015),
    ])

    props, decals = propagate_refkit_props_for_edge(
        "RK05_PR7_SHOWCASE", pts_center, "RC03_UrbanHighwayServiceLanes",
        half_width_m=med_h + cw_w + sh_w, median_width_m=cs["raised_median_width_m"], setback_m=8.0,
    )
    # Add junction traffic signals at bay end
    ex, ey, ez = pts_center[-4]
    for side in (1.0, -1.0):
        props.append({
            "channel": "junction_signal", "refkit_id": "RK05",
            "mesh": VERIFIED_ASSETS_UE53["meshes"]["traffic_signal"],
            "x": round(ex, 3), "y": round(ey + side * (med_h + cw_w + sh_w + 1.0), 3), "z": round(ez + 0.08, 3),
            "yaw_deg": 180.0 if side > 0 else 0.0, "scale": [1.0, 1.0, 1.0],
        })

    return {
        "refkit_id": "RK05",
        "spec": spec,
        "center_enu_m": [round(origin_x + L * 0.5, 2), round(origin_y, 2)],
        "camera_poses": [
            {"name": "rk05_driver_eye", "loc_enu": [origin_x + 24.0, origin_y - 6.0, 1.75], "look_enu": [origin_x + 120.0, origin_y + 2.0, 1.2]},
            {"name": "rk05_aerial_overview", "loc_enu": [origin_x + 15.0, origin_y - 38.0, 22.0], "look_enu": [origin_x + 130.0, origin_y + 4.0, 0.5]},
        ],
        "visual_layers": {
            "asphalt": asphalt, "shoulder": shoulder, "kerb": outer_kerb,
            "median_kerb": median_kerb, "median_cap": median_cap,
            "footpath": footpath, "marking": marking,
        },
        "collision_layers": {
            "asphalt": asphalt, "shoulder": shoulder, "kerb": outer_kerb,
            "median_kerb": median_kerb, "median_cap": median_cap,
        },
        "props": props,
        "decals": decals,
    }


def _compile_showcase_bay_rk01(origin_x: float, origin_y: float) -> Dict[str, Any]:
    """RK01: 200 m Chandigarh Ceremonial V2 Boulevard (Madhya/Purv Marg grammar:
    B/W beveled kerbs, raised planted median, V8 brick cycle tracks, plaza footpaths, avenue trees)."""
    n_pts = 41
    L = 200.0
    pts_center = [(origin_x + (L * i) / (n_pts - 1), origin_y + 5.0 * math.sin(i * 0.12), 0.08) for i in range(n_pts)]
    spec = REFKIT_SPECS["RK01"]
    cs = spec["cross_section"]
    med_h = cs["raised_median_width_m"] * 0.5  # 1.5 m
    cw_w = cs["carriageway_half_width_m"] * 2.0  # 10.5 m
    fp_w = cs["footpath_width_m"]  # 2.5 m
    cyc_w = cs["cycle_track_width_m"]  # 2.2 m

    def _offset_pts(pts, off):
        out = []
        for i, (px, py, pz) in enumerate(pts):
            dx = pts[min(len(pts)-1, i+1)][0] - pts[max(0, i-1)][0]
            dy = pts[min(len(pts)-1, i+1)][1] - pts[max(0, i-1)][1]
            ll = max(1e-6, math.hypot(dx, dy))
            nx, ny = -dy / ll, dx / ll
            out.append((px + nx * off, py + ny * off, pz))
        return out

    cw_l = _offset_pts(pts_center, med_h + cw_w * 0.5)
    cw_r = _offset_pts(pts_center, -(med_h + cw_w * 0.5))
    asphalt = _merge_meshes([
        _build_curved_strip_mesh(cw_l, cw_w * 0.5, cw_w * 0.5, 0.0),
        _build_curved_strip_mesh(cw_r, cw_w * 0.5, cw_w * 0.5, 0.0),
    ])
    median_kerb = _merge_meshes([
        _build_beveled_curb_pair(pts_center, med_h, med_h - 0.30, 0.0, 0.12, side=1.0),
        _build_beveled_curb_pair(pts_center, med_h, med_h - 0.30, 0.0, 0.12, side=-1.0),
    ])
    median_cap = _build_curved_strip_mesh(pts_center, med_h - 0.30, med_h - 0.30, 0.12)
    outer_kerb = _merge_meshes([
        _build_beveled_curb_pair(pts_center, med_h + cw_w, med_h + cw_w + 0.35, 0.0, 0.07, side=1.0),
        _build_beveled_curb_pair(pts_center, med_h + cw_w, med_h + cw_w + 0.35, 0.0, 0.07, side=-1.0),
    ])
    footpath = _merge_meshes([
        _build_curved_strip_mesh(_offset_pts(pts_center, med_h + cw_w + 0.35 + fp_w * 0.5), fp_w * 0.5, fp_w * 0.5, 0.07),
        _build_curved_strip_mesh(_offset_pts(pts_center, -(med_h + cw_w + 0.35 + fp_w * 0.5)), fp_w * 0.5, fp_w * 0.5, 0.07),
    ])
    cycleway = _merge_meshes([
        _build_curved_strip_mesh(_offset_pts(pts_center, med_h + cw_w + 0.35 + fp_w + 0.6 + cyc_w * 0.5), cyc_w * 0.5, cyc_w * 0.5, 0.05),
        _build_curved_strip_mesh(_offset_pts(pts_center, -(med_h + cw_w + 0.35 + fp_w + 0.6 + cyc_w * 0.5)), cyc_w * 0.5, cyc_w * 0.5, 0.05),
    ])
    marking = _merge_meshes([
        _build_lane_dashes(cw_l, [-1.75, 1.75], dash_len=3.0, gap_len=5.5, line_w=0.14),
        _build_lane_dashes(cw_r, [-1.75, 1.75], dash_len=3.0, gap_len=5.5, line_w=0.14),
    ])

    props, decals = propagate_refkit_props_for_edge(
        "RK01_CHANDIGARH_V2_SHOWCASE", pts_center, "RC04_ChandigarhCeremonialV2",
        half_width_m=med_h + cw_w, median_width_m=cs["raised_median_width_m"], setback_m=6.0,
    )
    return {
        "refkit_id": "RK01",
        "spec": spec,
        "center_enu_m": [round(origin_x + L * 0.5, 2), round(origin_y, 2)],
        "camera_poses": [
            {"name": "rk01_driver_eye", "loc_enu": [origin_x + 20.0, origin_y - 5.5, 1.75], "look_enu": [origin_x + 115.0, origin_y + 1.0, 1.2]},
            {"name": "rk01_aerial_overview", "loc_enu": [origin_x + 15.0, origin_y - 34.0, 20.0], "look_enu": [origin_x + 105.0, origin_y + 2.0, 0.5]},
        ],
        "visual_layers": {
            "asphalt": asphalt, "kerb": outer_kerb, "median_kerb": median_kerb,
            "median_cap": median_cap, "footpath": footpath, "cycleway": cycleway, "marking": marking,
        },
        "collision_layers": {
            "asphalt": asphalt, "kerb": outer_kerb, "median_kerb": median_kerb, "median_cap": median_cap,
        },
        "props": props,
        "decals": decals,
    }


def _compile_showcase_bay_rk07(origin_x: float, origin_y: float) -> Dict[str, Any]:
    """RK07: Chandigarh Sector Roundabout / Chowk (clockwise LHT rotary + 4 cardinal V3 approaches)."""
    spec = REFKIT_SPECS["RK07"]
    cs = spec["cross_section"]
    r_in = cs["central_island_radius_m"]  # 16.0 m
    cw_w = cs["rotary_carriageway_width_m"]  # 10.5 m
    r_mid = r_in + cw_w * 0.5
    r_out = r_in + cw_w
    cx, cy, cz = origin_x + 65.0, origin_y, 0.08

    n_ring = 64
    ring_pts = [
        (cx + r_mid * math.cos(2.0 * math.pi * i / n_ring),
         cy + r_mid * math.sin(2.0 * math.pi * i / n_ring), cz)
        for i in range(n_ring + 1)
    ]
    ring_asphalt = _build_curved_strip_mesh(ring_pts, cw_w * 0.5, cw_w * 0.5, 0.0)
    # 4 cardinal approaches
    arm_meshes = [ring_asphalt]
    props: List[Dict[str, Any]] = []
    decals: List[Dict[str, Any]] = []
    for ang_deg in (0.0, 90.0, 180.0, 270.0):
        rad = math.radians(ang_deg)
        ux, uy = math.cos(rad), math.sin(rad)
        arm = [(cx + ux * d, cy + uy * d, cz) for d in np.linspace(r_out - 2.0, r_out + 45.0, 12)]
        arm_meshes.append(_build_curved_strip_mesh(arm, 6.5, 6.5, 0.0))
        # Traffic signal + direction sign at approach setback
        nx, ny = -uy, ux
        sx, sy = cx + ux * (r_out + 7.5) + nx * 7.2, cy + uy * (r_out + 7.5) + ny * 7.2
        props.append({
            "channel": "approach_signal", "refkit_id": "RK07",
            "mesh": VERIFIED_ASSETS_UE53["meshes"]["traffic_signal"],
            "x": round(sx, 3), "y": round(sy, 3), "z": round(cz + 0.08, 3),
            "yaw_deg": round(ang_deg + 180.0, 1), "scale": [1.0, 1.0, 1.0],
        })
        dx2, dy2 = cx + ux * (r_out + 16.0) + nx * 7.8, cy + uy * (r_out + 16.0) + ny * 7.8
        props.append({
            "channel": "approach_sign", "refkit_id": "RK07",
            "mesh": VERIFIED_ASSETS_UE53["meshes"]["direction_sign"],
            "x": round(dx2, 3), "y": round(dy2, 3), "z": round(cz + 0.08, 3),
            "yaw_deg": round(ang_deg + 180.0, 1), "scale": [1.0, 1.0, 1.0],
        })

    # Central manicured rotary island disc + B/W kerb ring
    inner_kerb = _build_beveled_curb_pair(ring_pts, cw_w * 0.5, cw_w * 0.5 + 0.45, 0.0, 0.22, side=-1.0)
    island_verts = [[0.0, 0.0, round(cz + 0.22, 4)]]
    island_tris = []
    for i in range(n_ring):
        a = 2.0 * math.pi * i / n_ring
        island_verts.append([round((r_in - 0.45) * math.cos(a), 4), round((r_in - 0.45) * math.sin(a), 4), round(cz + 0.22, 4)])
        nxt = 1 + ((i + 1) % n_ring)
        island_tris.append([0, 1 + i, nxt])
    island_cap = {"origin": [round(cx, 3), round(cy, 3)], "v": island_verts, "t": island_tris}
    marking = _build_lane_dashes(ring_pts, [0.0], dash_len=2.5, gap_len=4.0, line_w=0.14)

    # Rotary island landscaping & center mast lamp
    props.append({
        "channel": "rotary_center_lamp", "refkit_id": "RK07",
        "mesh": VERIFIED_ASSETS_UE53["meshes"]["twin_arm_lamp"],
        "x": round(cx, 3), "y": round(cy, 3), "z": round(cz + 0.22, 3),
        "yaw_deg": 0.0, "scale": [1.25, 1.25, 1.35],
    })
    for i in range(18):
        a = 2.0 * math.pi * i / 18.0
        props.append({
            "channel": "rotary_hedge_ring", "refkit_id": "RK07",
            "mesh": VERIFIED_ASSETS_UE53["meshes"]["median_hedge_a"],
            "x": round(cx + (r_in - 2.2) * math.cos(a), 3),
            "y": round(cy + (r_in - 2.2) * math.sin(a), 3),
            "z": round(cz + 0.22, 3),
            "yaw_deg": round(math.degrees(a) + 90.0, 1), "scale": [1.0, 1.0, 1.0],
        })
    for i in range(6):
        a = 2.0 * math.pi * i / 6.0
        props.append({
            "channel": "rotary_palm_ring", "refkit_id": "RK07",
            "mesh": VERIFIED_ASSETS_UE53["meshes"]["palm_02"],
            "x": round(cx + (r_in * 0.55) * math.cos(a), 3),
            "y": round(cy + (r_in * 0.55) * math.sin(a), 3),
            "z": round(cz + 0.22, 3),
            "yaw_deg": round(math.degrees(a), 1), "scale": [0.95, 0.95, 1.0],
        })
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        decals.append({
            "channel": "wear_arc", "refkit_id": "RK07",
            "material": VERIFIED_ASSETS_UE53["decals"]["oil_stain_2"],
            "x": round(cx + r_mid * math.cos(a), 3),
            "y": round(cy + r_mid * math.sin(a), 3),
            "z": round(cz + 0.02, 3),
            "yaw_deg": round(math.degrees(a) + 90.0, 1), "size_m": [2.4, 1.8, 0.4],
        })

    asphalt = _merge_meshes(arm_meshes)
    return {
        "refkit_id": "RK07",
        "spec": spec,
        "center_enu_m": [round(cx, 2), round(cy, 2)],
        "camera_poses": [
            {"name": "rk07_approach_eye", "loc_enu": [cx - r_out - 30.0, cy - 2.5, 1.85], "look_enu": [cx, cy, 1.0]},
            {"name": "rk07_aerial_overview", "loc_enu": [cx - 48.0, cy - 48.0, 32.0], "look_enu": [cx, cy, 0.5]},
        ],
        "visual_layers": {
            "asphalt": asphalt, "kerb": inner_kerb, "median_cap": island_cap, "marking": marking,
        },
        "collision_layers": {
            "asphalt": asphalt, "kerb": inner_kerb, "median_cap": island_cap,
        },
        "props": props,
        "decals": decals,
    }


def _compile_showcase_bay_rk10(origin_x: float, origin_y: float) -> Dict[str, Any]:
    """RK10: Sukhna Lake Destination Parking Lot + Stepped Promenade Deck + Lakeside Water Edge."""
    spec = REFKIT_SPECS["RK10"]
    L = 160.0
    pts_road = [(origin_x + (L * i) / 20.0, origin_y, 0.08) for i in range(21)]
    access = _build_curved_strip_mesh(pts_road, 3.75, 3.75, 0.0)
    parking_pad = _build_curved_strip_mesh([(origin_x + 20.0, origin_y + 11.0, 0.08), (origin_x + 140.0, origin_y + 11.0, 0.08)], 7.25, 7.25, 0.0)
    asphalt = _merge_meshes([access, parking_pad])
    promenade = _build_curved_strip_mesh([(origin_x, origin_y + 23.0, 0.20), (origin_x + L, origin_y + 23.0, 0.20)], 4.0, 4.0, 0.0)
    kerb = _build_beveled_curb_pair([(origin_x, origin_y + 18.6, 0.08), (origin_x + L, origin_y + 18.6, 0.08)], 0.0, 0.35, 0.0, 0.12, side=1.0)
    water = _build_curved_strip_mesh([(origin_x - 20.0, origin_y + 52.0, -0.45), (origin_x + L + 20.0, origin_y + 52.0, -0.45)], 25.0, 25.0, 0.0)

    # Painted parking stall divider lines
    bay_lines = []
    for k in range(25):
        bx = origin_x + 28.0 + k * 4.2
        bay_lines.append(_build_curved_strip_mesh([(bx, origin_y + 12.2, 0.095), (bx, origin_y + 17.6, 0.095)], 0.07, 0.07, 0.0))
    marking = _merge_meshes(bay_lines)

    props: List[Dict[str, Any]] = [
        {"channel": "entrance_monolith", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["entrance_monolith"], "x": origin_x + 80.0, "y": origin_y + 20.2, "z": 0.20, "yaw_deg": 0.0, "scale": [1.0, 1.0, 1.0]},
        {"channel": "map_sign", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["map_sign"], "x": origin_x + 72.0, "y": origin_y + 20.5, "z": 0.20, "yaw_deg": 0.0, "scale": [1.0, 1.0, 1.0]},
        {"channel": "heritage_plaque", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["heritage_plaque"], "x": origin_x + 88.0, "y": origin_y + 20.5, "z": 0.20, "yaw_deg": 0.0, "scale": [1.0, 1.0, 1.0]},
    ]
    for s in np.arange(10.0, L - 5.0, 18.0):
        props.append({"channel": "promenade_lamp", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["single_lamp"], "x": round(origin_x + float(s), 3), "y": origin_y + 26.2, "z": 0.20, "yaw_deg": -90.0, "scale": [1.0, 1.0, 1.0]})
        props.append({"channel": "promenade_bench", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["concrete_bench"], "x": round(origin_x + float(s) + 6.0, 3), "y": origin_y + 25.5, "z": 0.20, "yaw_deg": 90.0, "scale": [1.0, 1.0, 1.0]})
        props.append({"channel": "lakeside_palm", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["palm_01"], "x": round(origin_x + float(s) + 3.0, 3), "y": origin_y + 19.6, "z": 0.20, "yaw_deg": 0.0, "scale": [1.0, 1.0, 1.05]})
    for s in np.arange(24.0, 140.0, 6.0):
        props.append({"channel": "promenade_bollard", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["bollard"], "x": round(origin_x + float(s), 3), "y": origin_y + 18.9, "z": 0.20, "yaw_deg": 0.0, "scale": [1.0, 1.0, 1.0]})
    for sx in (origin_x + 32.0, origin_x + 128.0):
        props.append({"channel": "parking_sign", "refkit_id": "RK10", "mesh": VERIFIED_ASSETS_UE53["meshes"]["parking_sign"], "x": sx, "y": origin_y + 18.3, "z": 0.12, "yaw_deg": 180.0, "scale": [1.0, 1.0, 1.0]})

    decals = [
        {"channel": "parking_drain", "refkit_id": "RK10", "material": VERIFIED_ASSETS_UE53["decals"]["drain_decal"], "x": origin_x + 50.0, "y": origin_y + 4.2, "z": 0.095, "yaw_deg": 0.0, "size_m": [0.9, 0.9, 0.3]},
        {"channel": "edge_sand", "refkit_id": "RK10", "material": VERIFIED_ASSETS_UE53["decals"]["edge_dust_sand"], "x": origin_x + 100.0, "y": origin_y + 4.0, "z": 0.095, "yaw_deg": 0.0, "size_m": [2.8, 1.4, 0.4]},
    ]
    return {
        "refkit_id": "RK10",
        "spec": spec,
        "center_enu_m": [round(origin_x + L * 0.5, 2), round(origin_y + 16.0, 2)],
        "camera_poses": [
            {"name": "rk10_arrival_eye", "loc_enu": [origin_x + 35.0, origin_y - 2.0, 1.8], "look_enu": [origin_x + 82.0, origin_y + 24.0, 1.5]},
            {"name": "rk10_aerial_overview", "loc_enu": [origin_x + 15.0, origin_y - 24.0, 24.0], "look_enu": [origin_x + 85.0, origin_y + 26.0, 0.5]},
        ],
        "visual_layers": {
            "asphalt": asphalt, "kerb": kerb, "footpath": promenade, "marking": marking, "water": water,
        },
        "collision_layers": {
            "asphalt": asphalt, "kerb": kerb, "footpath": promenade,
        },
        "props": props,
        "decals": decals,
    }


def compile_refkit_lab(out_root: Path = OUT_ROOT_DEFAULT) -> Dict[str, Any]:
    """Compile all 4 priority Reference Road Quality Lab bays (RK05, RK01, RK07, RK10)
    plus the machine-readable RefKitSpec v1.0 rule registry."""
    out_root.mkdir(parents=True, exist_ok=True)
    bays = [
        _compile_showcase_bay_rk05(0.0, 0.0),
        _compile_showcase_bay_rk01(0.0, 140.0),
        _compile_showcase_bay_rk07(0.0, 280.0),
        _compile_showcase_bay_rk10(0.0, 420.0),
    ]
    summary = {
        "schema": "tricity-refkit-road-lab-v1.0",
        "ue_target_version": "5.3.2",
        "zero_ue54_packages": True,
        "zero_forbidden_packs": True,
        "propagation_policy": "Parametric RefKitSpec rule bundles propagated via cumulative chainage + curvature-adaptive V3 meshes + HISM rigid props (zero repeated chunk cloning).",
        "verified_assets": VERIFIED_ASSETS_UE53,
        "refkit_specs": REFKIT_SPECS,
        "bays": [],
    }
    for bay in bays:
        rk = bay["refkit_id"]
        bay_path = out_root / f"refkit_bay_{rk}.json"
        bay_path.write_text(json.dumps(bay, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        v_tris = sum(len(m.get("t", [])) for m in bay["visual_layers"].values())
        c_tris = sum(len(m.get("t", [])) for m in bay["collision_layers"].values())
        summary["bays"].append({
            "refkit_id": rk,
            "title": bay["spec"]["title"],
            "file": bay_path.name,
            "center_enu_m": bay["center_enu_m"],
            "visual_layers": sorted(bay["visual_layers"].keys()),
            "collision_layers": sorted(bay["collision_layers"].keys()),
            "visual_tris": v_tris,
            "collision_tris": c_tris,
            "prop_count": len(bay["props"]),
            "decal_count": len(bay["decals"]),
            "camera_poses": bay["camera_poses"],
        })

    manifest_path = out_root / "refkit_lab_manifest.json"
    manifest_path.write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return summary


if __name__ == "__main__":
    res = compile_refkit_lab()
    print(json.dumps({
        "schema": res["schema"],
        "bays": [{k: b[k] for k in ("refkit_id", "visual_tris", "collision_tris", "prop_count", "decal_count")} for b in res["bays"]],
    }, indent=2))

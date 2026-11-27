"""Milestone C9 & C10 — Create Organized `Content/Tricity_UT/Audio/` Hierarchy & Offline Audio Registry."""
import json
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(r"D:\uegame\amityhorror")
AUDIO_ROOT = ROOT / "Content" / "Tricity_UT" / "Audio"

FOLDERS = [
    "Ambience/City", "Ambience/Residential", "Ambience/Lake", "Ambience/Forest",
    "Ambience/Construction", "Ambience/Rain", "Ambience/Night",
    "Characters/Footsteps", "Characters/Clothing", "Characters/Interaction",
    "Vehicles/Engines", "Vehicles/Tyres", "Vehicles/Horns", "Vehicles/Doors", "Vehicles/Collisions",
    "Buildings/Doors", "Buildings/Fans", "Buildings/Rooms", "Buildings/Staircases",
    "Shops", "Water", "Boats", "Weapons", "Horror", "UI", "Phone", "Music",
]


def main():
    for rel in FOLDERS:
        (AUDIO_ROOT / rel).mkdir(parents=True, exist_ok=True)

    registry = {
        "schema": "tricity-audio-library-registry-v1",
        "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "engine_backend": "UE5.3_Native_AudioMixer_MetaSounds",
        "optional_spatial_extension": "SteamAudio (Apache-2.0, UE5.3 Engine Plugin — selective interior/horror only)",
        "licensing_policy": {
            "allowed_licenses": ["CC0", "CC-BY (with attribution in Credits)", "Original/Custom"],
            "prohibited_licenses": ["CC-BY-NC", "Ripped/Proprietary"],
        },
        "submixes": [
            {"name": "SM_Tricity_Master", "default_volume": 1.0},
            {"name": "SM_Tricity_SFX", "parent": "SM_Tricity_Master", "default_volume": 0.9},
            {"name": "SM_Tricity_Ambience", "parent": "SM_Tricity_Master", "default_volume": 0.75},
            {"name": "SM_Tricity_Vehicles", "parent": "SM_Tricity_Master", "default_volume": 0.85},
            {"name": "SM_Tricity_Dialogue", "parent": "SM_Tricity_Master", "default_volume": 1.0},
            {"name": "SM_Tricity_VoiceChat", "parent": "SM_Tricity_Master", "default_volume": 1.0},
            {"name": "SM_Tricity_Music", "parent": "SM_Tricity_Master", "default_volume": 0.65},
            {"name": "SM_Tricity_UI", "parent": "SM_Tricity_Master", "default_volume": 0.8},
            {"name": "SM_Tricity_Horror", "parent": "SM_Tricity_Master", "default_volume": 0.95},
        ],
        "concurrency_budgets": {
            "Footsteps": {"max_voices": 6, "resolution": "StopLowestPriority", "virtualize": False},
            "Vehicles": {"max_voices": 8, "resolution": "StopFarthestThenOldest", "virtualize": True},
            "Ambience": {"max_voices": 6, "resolution": "StopQuietest", "virtualize": True},
            "Weapons": {"max_voices": 8, "resolution": "StopOldest", "virtualize": False},
            "Horror": {"max_voices": 4, "resolution": "StopLowestPriority", "virtualize": False},
            "UI": {"max_voices": 4, "resolution": "PreventNew", "virtualize": False},
        },
        "surface_footsteps_10": [
            {"surface": "Asphalt", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Asphalt", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Concrete", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Concrete", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Tiles", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Tiles", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Grass", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Grass", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Soil", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Soil_Dry", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Mud", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Mud", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Gravel", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Gravel", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Wood", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Wood", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "Metal", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Metal", "folder": "Characters/Footsteps", "variations_required": 4},
            {"surface": "ShallowWater", "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_ShallowWater", "folder": "Characters/Footsteps", "variations_required": 4},
        ],
        "regional_ambience_profiles": {
            "Sector82A": ["Ambience/Residential", "Ambience/Construction", "Buildings/Fans", "Shops"],
            "Chandigarh": ["Ambience/City", "Ambience/Residential"],
            "SukhnaLake": ["Ambience/Lake", "Water", "Boats"],
            "ShivalikForest": ["Ambience/Forest", "Ambience/Night"],
            "HorrorInterior": ["Horror", "Buildings/Doors", "Buildings/Rooms"],
        },
        "vehicle_audio_channels": ["EngineLoop_MetaSound_RPM", "AccelerationLayer", "BrakeSqueal", "TyreRoll_DryWet", "GearShift", "Horn_IndianDualTone", "DoorOpenClose", "CabinOcclusion_LPF", "CollisionImpact"],
        "attribution_ledger": [
            {"source": "Kenney.nl UI & Impact Audio", "url": "https://www.kenney.nl/assets", "license": "CC0", "attribution_required": False, "status": "APPROVED_CANDIDATE"},
            {"source": "Freesound.org Verified CC0/CC-BY Ambience", "url": "https://freesound.org/", "license": "CC0 / CC-BY ONLY (NO CC-BY-NC)", "attribution_required": True, "status": "APPROVED_CANDIDATE"},
        ],
    }
    (AUDIO_ROOT / "audio_library_registry.json").write_text(json.dumps(registry, indent=2), encoding="utf-8")
    print(f"AUDIO_REGISTRY_OK: {len(FOLDERS)} directories + audio_library_registry.json created under {AUDIO_ROOT}")


if __name__ == "__main__":
    main()

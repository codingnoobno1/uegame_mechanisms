# 21 · Content and source organisation (W23, W24)

## Current conventions (VERIFIED)
`Content/Tricity_UT/{Audio, Buildings/PG, Chandigarh(empty), Data(empty), Environment, MasterWorld, Mohali (625 files: Sector_82A generated roads/terrain),
OWS_Phase3A (713 files), Panchkula(empty), Shared, Simulation (1,374 files: vehicle lab, Sukhna), UI}` + third-party packs at `Content/*`.

## Proposed target (conceptual; migrate only when a component is touched)
```
Content/Tricity_UT/
  Core/        SharedMaterials  SharedTextures  ArchitectureKits  Furniture  InteriorModules  Foliage  GameplayDefinitions
  World/       Global/{Skyline, TerrainBackdrop, RegionalProxies}
               Mohali/Sector82A/{Infrastructure, Neighbourhoods, BuildingInstances, RegionalHLOD, EnvironmentalAssets}
               Chandigarh/{Residential, Commercial, SukhnaLake, Institutions}   Panchkula/…   Shivalik/{RegionalTerrain, TerrainTiles, ForestCanopy, DetailedVegetation, GameplayTrails}
  Architecture/ Exteriors/<class>/SM_EXT_<id>   Interiors/<class>/<id>/L_INT_<id>_*   Landmarks/<LM_id>/   Construction/  Utility/
  Missions/    Shared  Residential  Commercial  Horror  Cinematics
  Rendering/   HLOD  FacadeAtlases  InteriorMapping  EnvironmentProfiles
  Gameplay/    Population  Interactions  PersistentState
```
Rules: placement (World/…/BuildingInstances, OFPA actors) references definitions (Architecture/…) — no copies; furniture only in Core/Furniture;
**existing paths stay** (`OWS_Phase3A/...`, `Buildings/PG/...`, `Mohali/Sectors/Sector_82A/...`) until that component is upgraded; then move once with a
redirector and fix-up in a major release. Antigravity folders are moved only by Antigravity.

## WorldCompiler ownership (W24)
```
WorldCompiler/
  Geography/  Terrain/  Infrastructure/              (Antigravity: tricity/, AssetPipeline/, WorldData/Compiled_v2 today)
  Architecture/ ExteriorCompiler (ows_arch/arch_kit, arch_far)  InteriorCompiler (pg_factory, arch_prepare interiors)
                ApertureCompiler (new: emits contracts)  LandmarkCompiler (new, mostly manual assets)
  Collision/ Navigation/ Rendering/{LODCompiler (ows_batch_ue + ows_validate), HLODCompiler, SkylineCompiler}
  Environment/ Gameplay/ DependencyGraph/ VersionRegistry/ ChangeTracking/ ReleaseManifest/
```
| Artifact kind | Where | Rule |
|---|---|---|
| authoring source | specs, kits, hand-made assets (`locked_manual`) | edited by people/agents |
| generated output | `.uasset` from builders | reproducible from source + code fingerprint |
| runtime assets | promoted generated output + manual assets | promoted only after validation |
| cached artifacts | DDC, LODSrc meshes, staging folders | disposable |
| cooked artifacts | `Saved/Cooked`, `Saved/StagedBuilds` | per build |
| distribution artifacts | release paks + `Releases/<version>` metadata | kept forever for patching |
**Overrides:** a generator never writes a path whose registry entry is `locked_manual`; manual improvements on generated buildings are stored as
override data (e.g. material swaps, added props) applied after regeneration, not as edits to generated files.

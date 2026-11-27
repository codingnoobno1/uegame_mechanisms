# 02 — Offline Visual Asset & Material Library Audit (Milestone 2)

- **Audit Script:** [`audit_asset_library.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/audit_asset_library.py)
- **Machine-Readable Outputs:** [`asset_inventory.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/asset_inventory.json), [`material_inventory.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/material_inventory.json)
- **Audit Method:** Pure offline binary `.uasset` package-header inspection (`EUnrealEngineObjectUE5Version <= 1009` for UE 5.3.2 compatibility) — executed without launching Unreal Editor while Claude held `UNREAL_EXCLUSIVE.lock`.

## 1. Project-Wide Summary (`Content/`)

| Metric | Measured Value |
|---|---|
| Asset Packs Scanned (excl. `__ExternalActors__` / `__ExternalObjects__`) | **`42`** |
| Total `.uasset` Files Audited | **`13,606`** (`75.73 GB`) |
| **UE 5.3.2 Compatible (`UE4` or `UE5 <= 1009`)** | **`13,148`** (`96.6%`) |
| **Incompatible with UE 5.3.2 (`UE5 > 1009`)** | **`458`** (`3.4%` — 100% isolated inside `Scene_RoadsideConstruction`, `UE5_v1012`) |
| Materials & Material Instances Cataloged | **`2,441`** (`1,590` MI, `848` M, `3` MPC; `2,329` compatible / `112` incompatible) |
| Environmental Candidate Assets Cataloged | **`5,593`** |

## 2. Classification Breakdown (Milestone 2 Categories 1–6)

| Classification | Count | Key Packs & Disposition |
|---|---:|---|
| **1. Production-Ready** | `5,708` | `Megascans` (2K surfaces, river stone, curbs, debris), `Megascans_2K` (18 ground surfaces), `STF` (green trees, pines, bushes, flowers), `PN_OpenWorldFoliage`, `Watermills` (Sukhna water & river rocks), `AutomotiveBridgeScene` (lamp posts), `Tricity_UT` (non-greybox & Claude `OWS_Phase3A` READ-ONLY) |
| **2. Reusable with Better Materials** | `7,358` | `Megascans_4K` (downsample/stream 2K runtime), `ModularBuildingSet`, `TMSportsEquipmentPack2`, `TMBackyardPack2`, `FreeFurniturePack`, `StarterContent`, `Tricity_UT/Shared` greybox materials |
| **5. Incompatible with UE 5.3.2** | `458` | **`Scene_RoadsideConstruction`** (`4.57 GB`, saved with `UE5_v1012` / UE 5.4 — cannot load in UE 5.3.2; do not reference; replace barricades/debris/props using Megascans debris + procedural GeometryScript) |
| **6. Requires Replacement** | `82` | **`EuropeanBeech`** heavy Nanite meshes (`10–226 MB` each, unsuitable for mobile & bulk HISM foliage — replaced in Sukhna Realism Pass 2 by proven lean `STF` `SM_green-tree01/02` meshes `<= 5.5 MB`) |

## 3. Key Reuse Rules Enforced Before Generating New Textures

- **Reuse verified Megascans & Megascans_2K** for natural earth, sand, clay, mud, gravel, rocky cliff, river stone wall, wooden planks, concrete curbs, and concrete debris.
- **Reuse verified `STF` & `PN_OpenWorldFoliage`** for mature broadleaf canopies, pines, shrubs, lawn grass, and flowers (do not regenerate trees that already render at 173–235 FPS!).
- **Reuse verified `Watermills`** water shader infrastructure for calm lake shading, augmenting with a dedicated wind-ripple normal map.
- **Generate ONLY genuine Indian urban/regional gaps** (Mohali residential cream/white/weathered plasters, Punjabi running-bond red brick, shuttered RCC concrete, patched Indian urban asphalt, Chandigarh alternating B&W kerbs, Sukhna cobblestone bund, painted iron gates, corrugated shop rolling shutters, cool-roof waterproofed concrete, and fictional Indian shopfront signage).

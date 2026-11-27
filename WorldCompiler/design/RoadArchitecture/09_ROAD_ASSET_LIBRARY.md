# 09 — Reusable Road Asset Library (R8)

**Machine-Readable Registry:** [`road_asset_registry.json`](road_asset_registry.json)  
**Audit Basis:** Direct read-only scan of all `13,606` `.uasset` files across `42` packs (`13,148` UE 5.3.2 compatible; `458` excluded in `Content/Scene_RoadsideConstruction` saved with UE 5.4 `UE5_v1012`; `82` heavy Nanite `EuropeanBeech` meshes excluded from bulk HISM).

---

## 1. Reuse-First Audit Strategy

Before commissioning a single new mesh, Phase 4B harvests **26 already-compatible asset groups** across `SukhnaLakeRealismAssets`, `Megascans`, `AutomotiveBridgeScene`, `STF`, `PN_OpenWorldFoliage`, `TMSportsEquipmentPack2`, and `Tricity_UT/Buildings/PG/Kit`, and scopes **only 22 genuinely missing Indian/Chandigarh-specific modular families (~44 mesh variants)**!

---

## 2. Family-by-Family Asset Count & Variation Matrix

### A. Road Infrastructure
| Asset Sub-Family | Reuse Existing (UE 5.3.2 Verified) | New Original Needed (Variants) | Placement / Instancing Strategy |
|---|---|---|---|
| Straight & Curved Kerbs | Procedural beveled kerb mesh (`compile_sukhna_stab`) + `Megascans/3D_Assets/Concrete_Curb_*` (4) | `0` (procedural mesh handles curves cleanly) | Baked into `252 m` road StaticMesh (`ComplexAsSimple`) |
| Dropped Kerbs / Driveway Ramps | — | `RA_Kerb_Dropped_Ramp` (`2`) | Procedural cut or HISM ramp at V4/V6 crossings & driveways |
| Median Borders | Procedural B&W beveled kerb | `0` | Baked into `252 m` road StaticMesh |
| Pavement Modules | Procedural pavement + `Megascans` pavestones (18 vars) | `0` | Baked mesh + localized HISM accent slabs |
| Drain Covers & Manholes | `SukhnaLakeRealismAssets/Props/SM_Realism_DrainGrate` (1) + `AutomotiveBridgeScene` decals (`MI_ManholeCover_02`, `MI_Drain`) | `RA_Manhole_CastIron_Round` (`2`) | HISM flush at kerb gutter every `35–45 m` (`NO_COLLISION`) |
| Speed Breakers (Indian Rumble) | — | `RA_SpeedBreaker_Indian_Rumble` (`2`) | HISM at V4 markets, V5 schools, PG entries (gentle Chaos ramp) |
| Guardrails & Highway Barriers | `Megascans/3D_Assets/Metal_Barricade_*` (2) + `Traffic_Cone_*` (2) + `Delineator_Post` (1) | `RA_Highway_WBeam_Guardrail_4m` (`3`), `RA_Jersey_Median_Barrier_2m` (`2`) | HISM modular spans along PR-7, bridges & Shivalik cliff curves |
| Bollards | `SukhnaLakeRealismAssets/Props/SM_Realism_Bollard` (1) | `0` (swap MI for stone/steel variants) | HISM at V4 plazas, V8 entries & Sukhna bund |

### B. Lighting (6 Families — 3 Reused, 3 New)
| Asset Sub-Family | Reuse Existing | New Original Needed (Variants) | Target Corridors |
|---|---|---|---|
| Chandigarh Twin-Arm Lamp | **`SM_Realism_TwinArmLamp`** (`10.5 m` galvanized Y-pole w/ LED, live!) | `0` (add LOD1/LOD2 + weathered MI) | V2 Margs (`Madhya/Jan/Uttar/Dakshin`), V3 Paths |
| Single-Arm Urban Lamp | `AutomotiveBridgeScene/SM_Lamp` (fix LODs) | `0` (MI tint swap) | V3 verges, Mohali established sectors |
| Highway High-Mast Pole | — | `RL_Highway_HighMast_14m` (`2`) | PR-7 Airport Rd, NH-5, major roundabouts (Tribune Chowk) |
| Residential Street Pole | `Tricity_UT/Buildings/PG/Kit/SM_PG_ElectricPole` (+LOD1) | `RL_Residential_Pole_6m` (`2`) | V5/V6 internal lanes, Mohali Sector 82A |
| Market / Park Pedestrian Lamp | — | `RL_Market_Pedestrian_Lamp_4m` (`2`) | Sector 17 Plaza, V4 SCO corridors, Sukhna Promenade |

### C. Traffic Control & Signage (9 Families — 5 Reused/Upgraded, 7 New Modular)
| Asset Sub-Family | Reuse Existing | New Original Needed (Variants) | Data-Driven Rule |
|---|---|---|---|
| Traffic Signal Poles & Heads | Upgrade `SM_Realism_TrafficSignal` into split pole + modular head | `RT_Signal_Pole_Cantilever_Modular` (`3`), `RT_Signal_Head_3Aspect_DynamicMI` (`2`), `RT_Pedestrian_Signal_Head` (`1`), `RT_Countdown_LED_Module` (`1`), `RT_Junction_Control_Cabinet` (`1`) | 1 `AJunctionTrafficController` per junction drives CustomPrimitiveData emissive states (`R11`) |
| Sector Direction & IRC:67 Signs | `SM_Realism_{DirectionSign,ParkingSign,MapSign}` + `Megascans/Stop_Slow_Traffic_Sign` | `RT_Sector_Board_Green_DataDriven` (`3`: overhead gantry, twin-post V2, single-post V3), `RT_IRC67_Regulatory_Cautionary_Signs` (`6` shared shapes w/ atlas MI) | Dynamic sector/road text from graph adjacency—never unique textures per sector! |

### D. Roadside Vegetation (Strict `NO_COLLISION` HISM Rule!)
| Asset Sub-Family | Reuse Existing | New Original Needed (Variants) | Regional Placement |
|---|---|---|---|
| Mature Broadleaf Avenue Trees | `STF/SM_green-tree01..02` (`<=5.5 MB`, proven `160 FPS` in Sukhna) | `RV_Indian_Avenue_Broadleaf_Neem_Amaltas` (`3`) | Chandigarh V2/V3/V7 mature green tunnels (`NO_COLLISION`) |
| Young Trees & Tree Guards | — | `RV_Young_Sapling_TreeGuard` (`2`) | Mohali Sector 82A / IT City developing avenues |
| Median Shrubs & Hedges | `SM_Realism_MedianHedge_A/B` + `STF/SM_bush*` | `RV_Median_Flowering_Bougainvillea_Oleander` (`2`) | V2 Margs, PR-7 Airport Rd, roundabout islands |
| Selective Ornamental Palms | `SM_Realism_Palm_01/02` (**MUST strip complex collision!**) | `0` | Sparingly in Mohali IT City / ornamental plazas ONLY |
| Grass & Shivalik Forest | `STF/SM_pine01..05`, `SM_pine-small01..03`, `SM_FarnGroup*`, `PN_OpenWorldFoliage/*` (36 meshes) | `0` | Shivalik foothills, Panchkula choes, Leisure Valley (`65 m` cull on grass) |

### E. Street Furniture
- **Reused:** `AutomotiveBridgeScene` (`SM_ConcreteBench`, `SM_Trashcan`), `TMSportsEquipmentPack2` (`SM_Waterfountain01`, `SM_RoomBench01`), `PG/Kit` (`SM_PG_Gate_Sliding`, `SM_PG_Gate_Pedestrian`, `SM_PG_Railing_MS`, `SM_PG_Signboard`).
- **New Original (`6` variants):** `RF_CTU_Bus_Shelter_Modern` (`2`), `RF_SmartBike_CycleStand_V8` (`1`), `RF_Roadside_Kiosk_Booth` (`2`), `RF_Parking_BoomBarrier` (`1`).

---

## 3. Summary Counts & Mandatory Quality Rules

- **Total Existing Compatible Asset Groups Reused:** **`26`**
- **Total New Original Mesh Families Required:** **`22` families (`~44` variants total)** — everything else achieved via Material Instance variation (`MI_*`) and Per-Instance Custom Data!
- **Mandatory Pre-Production Fixes:** (1) Generate LOD0–LOD3 on `AutomotiveBridgeScene` & `Megascans` props lacking LODs; (2) Strip `CTF_USE_COMPLEX_AS_SIMPLE` from `SM_Realism_Palm_01/02` and enforce `NO_COLLISION` on all foliage HISMs; (3) Permanently quarantine `Scene_RoadsideConstruction` (`UE5_v1012`).

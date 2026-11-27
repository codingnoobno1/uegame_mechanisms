# 06 · Material assignment

**Now (VERIFIED):**
- Every PG mesh uses temporary colour instances `MI_PG_<slot>` of `M_PG_Temp` (Color, Roughness, Metallic), in `/Game/Tricity_UT/Buildings/PG/Materials`.
- The first temporary colours follow the brief: white paint, black plastic, paver blocks, steel, and so on.
- Manifest: `manifests/pg_001_material_manifest.json`.

**Next (PLANNED):** swap each slot's material for a PBR instance **without rebuilding geometry**. Slots are named, and UVs are world-scale at 1 m, so this is one `static_materials` update per mesh, or a new MIC per slot for variants. Candidates below are real project paths (VERIFIED to exist in the registry). Their looks are **not yet verified** in a render; the "Fit" column is an expectation.

## 1. Slot map

| Slot | Used for | Temporary | Best existing candidate (project path) | Fit / work needed |
|---|---|---|---|---|
| `ExtPaint_White` | exterior plaster walls, slabs edges, chajjas, parapets | off-white | `/Game/AutomotiveBridgeScene/Materials/Environment/MI_ConcreteSmooth` (4K) tinted warm white | needs a fine **textured exterior paint** look; better a generated texture (07 · PG_T01) |
| `ExtPaint_Accent` | elevation frame, floor bands, pillars | beige | same base as above, tinted (MIC param) | variant colours via MIC |
| `IntPaint` | interior walls, ceilings | white | `/Game/StarterContent/Materials/M_Basic_Wall` | low detail; acceptable inside, or 07 · PG_T02 |
| `Concrete` | stairs structure, coping, terrace upstands, pole | grey | `/Game/AutomotiveBridgeScene/Materials/Environment/MI_ConcreteWall_02`, `/Game/StarterContent/Materials/M_Concrete_Poured` | good |
| `Granite` | stair treads, plinth band, sills, kitchen top, pillar caps | near-black | `/Game/StarterContent/Materials/M_Rock_Marble_Polished` tinted dark | Indian black granite missing → 07 · PG_T05 |
| `FloorTile` | room floors, balconies | warm beige | `/Game/Megascans/Surfaces/Patterned_Marble_Tiles_vichbctv/MI_Patterned_Marble_Tiles_vichbctv_2K`, `/Game/newmaps/Materials/MI_PolishedTile` | vitrified 600×600 look missing → 07 · PG_T03 |
| `BathTile` | bath floor + dado | blue-grey | `/Game/Megascans/Surfaces/Old_Ceramic_Tiles_vhqjefn/MI_Old_Ceramic_Tiles_vhqjefn_2K` | old/worn; clean 300×450 wall tile → 07 · PG_T04 |
| `TerraceFinish` | roof and terrace top | brown-grey | `/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/MI_Concrete_Pavement_wfxjchj_2K` | good stand-in for IPS / brick-bat coba; 07 · PG_T07 for the authentic look |
| `Metal_MSBlack` | railings, grills, gates, canopy frame | black | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_MetalSteelBlackened01`, `/Game/ModularBuildingSet/materials/Metal/metal_trim_black` | good (painted MS) |
| `Steel` | fixtures, ladder, sink, meter box | steel | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_MetalSteelStainless01` | good |
| `Aluminium` | window frames | aluminium | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_MetalAluminumClean01` | good |
| `Glass` | windows, doors, battens | dark tint | `/Game/newmaps/Materials/Glass2_Reflective` (exterior LOD0–1), `/Game/TMBackyardPack2/Backyard/_common/materials/MI_GlassClear01` (interior) | translucent only at LOD0–1; LOD2–3 keep an opaque reflective tint (08) |
| `Wood` | door leaves + frames, cabinets | dark brown | `/Game/StarterContent/Materials/M_Wood_Walnut`, `/Game/Megascans/Surfaces/Wooden_Planks_wczjegqs/MI_Wooden_Planks_wczjegqs_2K` | good (teak / sal look via tint) |
| `Plastic_Black` | water tanks, cables | black | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_PlasticMatte01Black` | good |
| `Plastic_White` | AC units, pipes, switch boards, appliances | white | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_PlasticEggshell01` | good |
| `Ceramic` | wash basins, insulators | white | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_PlasticGlossy01` (glossy white) | acceptable |
| `Paver` | front court | brown | `/Game/Megascans/3D_Assets/Combiner-pavestone-set-4-gray_xl3jadjqx/MI_Combiner-pavestone-set-4-gray_xl3jadjqx_2K` | good (Indian interlocking pavers are similar) |
| `Signboard` | PG name board | red | none | 07 · PG_T08 (fictional "Tricity Residency PG") |
| `TinSheet` | canopy roof | blue-grey | `/Game/ModularBuildingSet/materials/Metal/metal_shutters` | corrugation via normal map; check scale |
| `Rubber` | 2-wheeler tyres | black | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_RubberMatte01` | good |
| `Fabric` | curtains, notice board, seats | blue | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_FabricClean04Blue`, `…MI_FabricClean01Beige` | good |
| `Paint_Red` | LPG cylinder, extinguisher | red | `/Game/TMBackyardPack2/Backyard/_common/materials/MI_PlasticEggshell01` (tinted red) | good |
| `Marking` | parking lines | white | flat colour | fine as is |

## 2. Budget (brief's 38) vs plan

| Category | Brief | Plan | From project | To generate (07) |
|---|---|---|---|---|
| Exterior plaster | 4 | 4 (white, cream, beige accent, weathered) | 1 base (MI_ConcreteSmooth) + tints | 1 (PG_T01) |
| Concrete | 3 | 3 | 3 | 0 |
| Brick | 2 | 2 (boundary-wall variants) | 2 (`brick_wall_beige`, `M_Brick_Clay_New`) | 0 |
| Metal / painted metal | 4 | 4 | 4 | 0 |
| Glass | 2 | 2 | 2 | 0 |
| Wood / laminate | 4 | 4 | 3 | 1 (laminate, PG_T06) |
| Floor tiles | 4 | 4 | 2 | 2 (PG_T03 vitrified, Kota stone PG_T09) |
| Bathroom tiles | 3 | 3 | 1 | 1 (PG_T04) + tints |
| Interior wall finishes | 4 | 4 | 1 | 1 (PG_T02) + tints |
| Plastic / utilities | 3 | 3 | 3 | 0 |
| Decals / signs | 5 | 5 | 0 | 3 (PG_T08 sign, PG_T10 rain streaks, PG_T11 AC drip / stains) + 2 tint variants |
| **Total** | **38** | **38** | **~22 from existing** | **~10 generated** |

## 3. Rules for the PBR pass

- **Texture size caps:** 2048 max on Windows, 1024/512 on Android LOD groups. Many Megascans textures are 8K.
- **No baked shadows or AO in albedo** (brief). AO goes in its own channel.
- **MIC per variant:** colour and tint parameters only, so draw calls stay at one material per slot.
- **LOD3 / HLOD:** uses the same slots now. A baked atlas comes when the HLOD builder runs in World Partition (08).

# 03 — 67-Family Material & Texture Gap Analysis (Milestones 2 & 5)

- **Machine-Readable Registry:** [`texture_gap_registry.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/texture_gap_registry.json)

## 1. Resolution Strategy Across All 67 Target Families

Instead of generating 67 redundant texture sets (which bloats VRAM and shader complexity), every family was mapped against verified UE 5.3.2 project content first:

| Action | Families | Share | Engineering Rationale |
|---|---:|---:|---|
| **`REUSE_EXISTING`** | **`19`** | `28.4%` | Already covered by verified `Megascans`, `Megascans_2K`, `STF`, `PN_OpenWorldFoliage`, `Watermills`, and `StarterContent` assets |
| **`UPGRADE_PARAMETERIZED`** | **`17`** | `25.4%` | Covered cleanly via `M_Tricity_*` Material Instance parameters (MPC `RoadWetness`, `DirtAmount`, `BaseColorTint`, `RoughnessScale`) — **zero duplicate textures!** |
| **`GENERATE_AI_PBR` (Seamless PBR)** | **`25`** | `37.3%` | Genuine Indian regional material gaps; **20 prioritized in Batch 1** (Milestone 17) |
| **`GENERATE_AI_SHEET` (2D Sheets)** | **`6`** | `9.0%` | Indian fictional shopfront signage & architectural trim sheets (strictly separate from Claude's `OWS_FacadeAtlas.png`) |
| **Total Target Families** | **`67`** | `100%` | |

## 2. Category Breakdown

| Milestone 5 Category | Total | Reuse Existing | Parameterized Variant | New Seamless PBR | Signage / Trim Sheet |
|---|---:|---:|---:|---:|---:|
| 5.1 Roads | 6 | 0 | 2 (dusty edge, monsoon wet) | 4 (`weathered_grey`, `patched_urban` in Batch 1) | 0 |
| 5.2 Pavements, Kerbs & Stone | 8 | 3 | 0 | 5 (`concrete_slabs`, `kerb_bw`, `sukhna_cobblestone` in Batch 1) | 0 |
| 5.3 Natural Terrain | 10 | 6 | 0 | 4 (all 4 in Batch 1: lawn, dry Punjabi grass, forest floor, construction dirt) | 0 |
| 5.4 Plaster & Exteriors | 8 | 0 | 5 | 3 (all 3 in Batch 1: cream, white, weathered beige) | 0 |
| 5.5 Brick & Construction | 8 | 1 | 4 | 3 (`brick_punjabi_red`, `brick_rcc_raw_concrete` in Batch 1) | 0 |
| 5.6 Wood & Metals | 6 | 2 | 2 | 2 (both in Batch 1: painted iron gate, corrugated shutter) | 0 |
| 5.7 Roofs & Rooftop | 5 | 0 | 4 | 1 (`roof_waterproofed_concrete` in Batch 1) | 0 |
| 5.8 Water & Shoreline | 4 | 3 | 0 | 1 (`water_lake_ripple_normal` in Batch 1) | 0 |
| 5.9 Shopfronts & Signage | 6 | 0 | 0 | 0 | 6 (`sheet_01` + `sheet_02` built in Batch 1) |
| 5.10 Vegetation | 6 | 4 | 0 | 2 (both in Batch 1: Indian tree bark, organic flowering hedge) | 0 |

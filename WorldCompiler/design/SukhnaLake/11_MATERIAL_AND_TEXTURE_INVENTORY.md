# 11 · Material and texture inventory

Physical scale (scan area) and source texel density come from the Megascans asset JSON (`Documents\Megascans Library\Downloaded\UAssets\<id>\<id>.json`, key `scanArea`), so they are VERIFIED. Imported texture dimensions come from the asset-registry audit. The runtime resolution is a recommendation.

Runtime texel-density targets:

* Windows: about 1,024 px/m for surfaces under the player's feet and within arm's reach, 512 px/m for walls above 3 m, and hero signage up to 2,048 px/m.
* Android: 256–512 px/m.

## 1. Proposed master materials (≈ 12 for Sukhna; part of the 60–80 project masters)

| Master | Purpose | Notes |
|---|---|---|
| `M_Surface_Master` | Tiling PBR (BaseColor, Normal, packed ORD) with world-aligned option, macro variation, wetness, dirt mask | Replaces the many MS/legacy parents |
| `M_Surface_Blend_Master` | 2–3 layer vertex/RVT blend (paving + dirt + wet) | Promenade, parking |
| `M_Decal_Master` | DBuffer decals (stains, cracks, markings, kerb paint) | Megascans and Automotive decals |
| `M_Prop_Master` | Unique-UV props (BC, N, ORM) + colour tint | Benches, lamps, bins |
| `M_Glass_Master` | Translucent glass. Variants: clear / tinted / frosted / cheap opaque (mobile, far LOD). | Replaces 11+ glass masters |
| `M_Water_Lake` / `M_Water_Lake_Mobile` | See `05_` | |
| `M_Foliage_Master` | Two-sided foliage, subsurface, distance-limited wind | |
| `M_Sign_Master` | Atlas text, emissive mask, ageing | `10_` |
| `M_Metal_Painted_Master` | Painted steel (railings, kiosks, poles) with chipping/rust mask | Common need without a good existing master |
| `M_Fabric_Master` | Awnings, umbrellas, upholstery | TMBackyard sunshades |
| `M_Terrain_Master` | Landscape/terrain layers (grass, soil, sand, gravel) | |
| `M_Emissive_Light_Master` | Lamp heads, panel lights | |

## 2. Reusable surfaces by purpose

### Paving, promenade, plazas

| Asset | Source / path | Scan area | Source density | Imported size | Runtime (Win / Android) |
|---|---|---|---|---|---|
| Patterned Concrete Pavers | Bridge `vlxjbdd` | 2 × 2 m | 4,096 px/m | 2K (Tier2) | 2K / 1K |
| Stone Pavement | Bridge `ug4kbdus`. MyProject7 `/Game/Megascans` | 1 × 1 m | 8,192 px/m | 2K | 1K / 512 |
| Concrete Pavement | Bridge `wfxjchj`, `wlrvaf3`. `/Game/Megascans/Surfaces/Concrete_Pavement_*` | 2 × 2 m | 4,096 px/m | 2K | 2K / 1K |
| Chip Seal Pavement | Bridge `wirkdfrn` | 2 × 2 m | 4,096 px/m | 2K | 2K / 1K |
| Urban Street Pavestone Gray / Red | `/Game/Megascans/3D_Assets/Combiner-pavestone-set-*` (3D pavestones) | — | — | 2K | Mesh-based (Nanite on Win) |
| Concrete Slabs With Pebbles | `/Game/Megascans/Surfaces/Concrete_Slabs_With_Pebbles_vlxjaj2` | — | — | 2048 × 1024 | 2K / 1K |
| Sidewalk ×5, Curb ×3 | `/Game/AutomotiveBridgeScene` (`MI_Sidewalk_01–05`, `MI_Curb_01–03`) | — | — | **4K** | 2K / 1K |
| Concrete Curb (3D) ×4 | `/Game/Megascans/3D_Assets/Concrete_Curb_*`, Bridge `vlmib*` | 0.30 m section | — | 2K | mesh |

### Roads and parking

| Asset | Source | Scan area | Imported size | Runtime |
|---|---|---|---|---|
| Fine Road | Bridge `vgdlejpew`, `viciaalew`. `/Game/Megascans/Surfaces/Fine_Road_vgdlejpew` | **8 × 8 m** | 2K | 2K / 1K |
| Rough Asphalt | Bridge `vlpqdf1` (MyProject7 `/Game/Megascans`) | 2 × 2 m | 2K | 2K / 1K |
| Fine American Road, Marked Rough Road | Bridge `sjfnch0a`, `sjfnefxa`, `vh1lbhqs` | — | 2K | 2K / 1K |
| Asphalt Fine A/B, Cracked asphalt | `/Game/AutomotiveBridgeScene` (`MI_AsphaltFine`, `T_Asphalt_Cracked` **8K**) | — | 8K | Downsize to 2K |
| Decals: patches, potholes, concrete damage, drains, manhole, oil stain, sand | `/Game/AutomotiveBridgeScene/Decals/*`, Bridge `riyp2ep2`, `vh3odgzo`, `vgxobanfw`, `vgynebhfw` | — | 2K (some 2048 × 512) | 1K / 512 |
| Road and parking lines | Bridge `vclldh*` (parking), `ve3*`, `vh1oehbs`, `vh2neie`, `senrcul`, `vixpceh`. `/Game/Megascans/Decals/*`. | — | ≤2K | 1K / 512 |

### Walls, facades, structure

| Asset | Source | Scan area | Runtime |
|---|---|---|---|
| Concrete Facade | Bridge `uf0nbats` | 2 × 2 m | 2K / 1K |
| Concrete Block Wall | Bridge `ugsifevlw` | 2 × 2 m | 2K / 1K |
| Stained Concrete Wall | Bridge `ugxkfj0dy` | — | 2K / 1K |
| Worn Concrete | Bridge `vi4idez` | 2 × 1 m | 2K / 1K |
| Brick Facade, Decorative Brick Wall | Bridge `ufoqbe2g`, `vi0lbih` | 2 × 2 m | 2K / 1K |
| Curated Stone Facade | `/Game/Megascans/Surfaces/…vjqifhu`, Bridge | 2 × 2 m | 2K / 1K |
| River Stone Wall (retaining wall candidate) | `/Game/Megascans/Surfaces/…vfvkdcto`, Bridge | 2 × 1 m | 2K / 1K |
| Concrete wall / smooth | `/Game/AutomotiveBridgeScene` (`MI_ConcreteWall*`, `MI_ConcreteSmooth`) | — | 4K source → 2K |
| Painted plaster (Indian exterior) | **Gap** | — | `12_` |

### Interiors

| Asset | Source | Scan area | Runtime |
|---|---|---|---|
| Patterned Marble Tiles ×3 | `/Game/Megascans/Surfaces/Patterned_Marble_Tiles_*`, Bridge `vichbctv` (1.2 m), `vjhmchyv` (0.6 m), `vjhmcjkv` | 0.6–1.2 m | 2K / 1K |
| Arabescato, Travertino Giallo, Nero Tunezia, Verde Alpi/Guatemala marbles | Bridge | 1 × 1 / 2 × 1 m | 2K / 1K |
| Old Ceramic Tiles, Slate Floor Tiles, Stained Patterned Floor | `/Game/Megascans/Surfaces/*`, Bridge | 2 × 2 m | 2K / 1K |
| Wooden Floor ×4, Wooden Planks ×3, veneers (teak, walnut, mahogany, ash, oak) | `/Game/Megascans/Surfaces/Wooden_*`, Bridge | 2 × 2 m | 2K / 1K |
| Kota stone, granite counter tops, kitchen wall tiles | **Gap** | — | `12_` |

### Ground, shore, landscape

| Asset | Source | Scan area | Runtime |
|---|---|---|---|
| Dry Sand ×2 | `/Game/Megascans/Surfaces/Dry_Sand_xflsfcd`, Bridge `xfgpdii` | 2 × 2 m | 2K / 1K |
| Gravel Ground ×3 | `/Game/Megascans/Surfaces/Gravel_Ground_*` | 3 × 3 m (vmgmafun) | 2K / 1K |
| Soils (clay, dirt, mud, hardened) ×10 | `/Game/Megascans_4K/Surface/*` (4.23) | — | 4K → 2K |
| Weedy Dry Soil | Bridge `viudajm` | 2 × 2 m | 2K / 1K |
| Forest ground, roots, moss | `/Game/Megascans/Surfaces/*`, Bridge Nordic set | — | 2K (Nordic look, so use sparingly) |
| Grass (terrain layer) | Megascans_4K Grass_Uncut/Cut/Wild ×7 | — | 4K → 2K |

### Metals, glass, fabric

| Asset | Source | Note |
|---|---|---|
| Rusty Painted Metal Sheet ×2 | Bridge `vbzkeis`, `xhtnbhlg` | Kiosk shutters and sheds |
| Forged railing materials | MyProject7 `/Game/Venice_fast_building/…` `MI_forged_railing*` | Retexture to painted steel |
| Glass (clear, frosted, refractive, tinted) | `/Game/TMBackyardPack2` & `/Game/TMSportsEquipmentPack2` (`MI_GlassClear01`, `MI_GlassFrosted01`, `MI_GlassRefractive01`), `/Game/newmaps/Materials` (`Glass2_*`, `MI_Glass_Tinted`), `/Game/ModularBuildingSet/materials/Glass/*`, `/Game/MSPresets/M_MS_Glass_Material` | Consolidate into `M_Glass_Master` |
| Fabric (umbrellas) | `/Game/TMBackyardPack2` `MI_Sunshade*`, `MI_DeckChair01Fabric` | |

### Water (texture sources only, see `05_`)

`/Game/Watermills` (`MI_Riverbank_Pond`, `MI_PondScum`), `/Game/STF` (`M_water_panarReflection`), `/Game/TMBackyardPack2` (`M_Water`), MyProject7 `ProceduralBuildingGenerator` (`M_Water_Foam`, `M_SplashFoam`, `M_WaveSplash_*`).

## 3. Not to use (regional mismatch or cost)

* Icelandic / lava / volcanic / tundra / Nordic / gigantic-terrain Megascans in `/Game/Megascans`: 679 assets (155 meshes, 131 MIs, 392 textures, of which **355 are 8K**). This is most of the 41 GB folder. Wrong geology for the Shivalik foothills, and very heavy.
* EuropeanBeech as a final tree (wrong species, up to 439k tris, 8K).
* Paragon, EnvironmentPack1 fantasy materials, TokyoStylized materials (style clash).
* `Scene_RoadsideConstruction` (UE 5.4, unloadable).

## 4. Budget notes from the audit

* `/Game/Megascans` uses 41.4 GB on disk for 1,074 assets, because 370 textures are ≥ 8K. Set **Maximum Texture Size** to 2048 (hero 4096) on anything used for Sukhna, and use texture LOD groups so cooked builds don't ship 8K mips.
* Across the two Megascans folders (250 MIs: 200 in amityhorror, 50 in MyProject7), the parents are `M_MS_Default_Material` (131), `M_MS_Surface_Material` (73), `M_MS_Decal_Material` (26), `M_MS_Default_Fuzz_Material` (18) and `M_MS_Foliage_Material` (2). Re-parent the Sukhna subset to the project masters for consistency and mobile variants.

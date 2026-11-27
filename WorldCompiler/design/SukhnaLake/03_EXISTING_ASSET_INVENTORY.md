# 03 · Existing asset inventory

How this was measured (read-only):

* **Discovery:** every fixed drive (C:, D:, F:) was searched to depth 3–4 for asset libraries and `.uproject` files. VaultCache, Fab and Megascans folders were opened.
* **Unreal asset registry:** `WorldCompiler/asset_audit.py` was run headless (`UnrealEditor-Cmd -nullrhi`) on `amityhorror` and on `F:\pro1\pro\MyProject7`. It reads registry tags only (triangles, vertices, LODs, Nanite, collision, approximate size, texture dimensions/format, material parent) and loads or saves nothing. Side effect: Unreal wrote its normal log and cache files under `MyProject7\Saved` / `Intermediate`. Content was not touched.
* **Engine-version check:** the `++UE5+Release-x.y` stamp in each package header.
* Results: `data/audit_amityhorror.jsonl` (20,482 assets), `data/audit_MyProject7.jsonl` (3,702), `data/asset_inventory.csv` (13,567 rows after excluding generated/external actors), `data/pack_summary.json`, `data/sukhna_candidates.csv` (keyword-categorised; noisy, reviewed by hand below), `data/megascans_library.json`.

"Owned / downloaded / imported / usable":

* **Owned:** cannot be determined locally. The Fab library cache (`C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\FabLibrary\listings_v1.db`) has **0 listings**. Check ownership in the Epic/Fab account.
* **Downloaded:** files exist on disk outside a project (VaultCache, Megascans Library, Downloads).
* **Imported:** packages exist inside a project's `Content/`.
* **Usable:** imported **and** loadable by UE 5.3.2 (package version ≤ 5.3).

## 1. Checklist packs: local status

| Pack (from your list) | Status | Location |
|---|---|---|
| Twinmotion Materials Pack | **Not found on disk** | — |
| Vista Modern House Environment | **Not found** | — |
| Soul: City | **Not found** | — |
| BuildingGenerator | **Imported in another project**: `ProceduralBuildingGenerator`. The name match is likely but not confirmed to be the same listing. | `F:\pro1\pro\MyProject7\Content\ProceduralBuildingGenerator` |
| Realistic Rendering | **Not found** | — |
| Roadside Construction | **Imported but NOT usable in 5.3.2** (all 459 packages saved by UE 5.4) | `D:\uegame\amityhorror\Content\Scene_RoadsideConstruction` (/Game/Scene_RoadsideConstruction) |
| Advanced Glass Material Pack | **Not found** (other glass materials exist, see §3) | — |
| Automotive Bridge Scene | **Imported, usable** | `/Game/AutomotiveBridgeScene` |
| Vehicle Variety Pack / Vol. 2 | **Not found** | — |
| Procedural Nature Pack Vol. 1 | **Not found** | — |
| Plants Pack | **Imported in another project** | `F:\pro1\pro\MyProject7\Content\PlantsPack` |
| Urban Trash | **Not found**. Substitute litter meshes exist in another project. | `F:\pro1\pro\MyProject7\Content\ProceduralBuildingGenerator\Effects\Trash`, `…\TokyoStylizedEnvironment\Meshes\Street_Trash` |
| Bazaar | **Not found** | — |
| Unfinished Building | **Not found** | — |
| Automotive Materials | **Not found** (AutomotiveBridgeScene is a different product) | — |
| Arch Vis Polish Pack #2 | **Not found** | — |
| 4K Materials: Wood Flooring | **Not found** (Megascans wood floors/planks/veneers exist, see §4) | — |
| Quixel Megascans | **Imported** (3 folders in the project, 1 in MyProject7) **and downloaded** (Bridge library, 214 assets) | see §2, §4 |

Nothing was downloaded or purchased. The missing packs need your decision before any acquisition.

## 2. Imported packs in `D:\uegame\amityhorror` (UE 5.3)

Paths: filesystem `D:\uegame\amityhorror\Content\<Pack>` = Unreal `/Game/<Pack>`. Saved-with is the engine stamp found in package headers. Triangle values are per static mesh (median / max). "Simple coll." counts meshes with simple collision primitives, and "CaS" counts meshes using complex-as-simple.

| Pack | Disk | Assets | Static meshes | Tris med / max | Nanite | Simple coll. / CaS | Multi-LOD | Textures by size | Saved with | Sukhna relevance |
|---|---:|---:|---:|---|---:|---|---:|---|---|---|
| Megascans | 41.43 GB | 1,074 | 232 | 1,999 / 24,998 | 149 | 0 / 0 | 83 | 370 at 8K+, 242 at 2K | 5.0–5.3 | Surfaces (pavers, concrete pavement, marble, slate tiles, wood floors, sand, gravel), curbs, cones, barricade, modular building kits, road decals. Icelandic rocks are not regionally appropriate. |
| EuropeanBeech | 7.41 GB | 258 | 34 | 5,374 / 438,947 | 34 | 26 / 0 | 34 | 66 at 8K+ | 5.1 | Broadleaf trees as **stand-ins** only. Beech is not native to Chandigarh. |
| Megascans_4K / _2K | 3.93 / 1.12 GB | 449 / 448 | 190 / 190 | 382 / 36,859 | 0 | 190 / 0 | 190 | 4K / 2K | 4.23 | Granite rocks, logs, stumps, soils (clay, dirt, mud, sand), forest ground |
| TMBackyardPack2 | 3.27 GB | 636 | 146 | 8,876 / 426,312 | 0 | 140 / 0 | 141 | 212 at 4K | 4.27 | Sunshades/umbrellas (14 BPs), deck chairs, tables, planters, carports, pool/water meshes, frosted glass materials |
| STF (Pack03-LandscapePro) | 3.23 GB | 492 | 61 | 2,090 / 22,585 | 0 | 40 / 18 | 56 | 93 at 4K | 4.17–4.18 | Ground foliage (grass, fern, flower groups), planar-reflection water material (`M_water_panarReflection`), ocean shader |
| AutomotiveBridgeScene | 2.13 GB | 325 | 84 | 2,552 / 18,787 | 0 | 49 / 0 | 1 | 68 at 4K, 56 at 2K, 12 at 8K | 4.24–5.0 | **Civic street kit:** `SM_ConcreteBench`, `SM_Lamp` (2.35 m), `SM_Trashcan`, recycle can, `SM_RailTopSection`, curbs, sidewalks, asphalt/concrete decals (potholes, patches, drains, manhole, oil, painted lines), weeds |
| StarterBundle | 1.99 GB | 1,760 | 289 | 1,850 / 38,552 | 0 | 272 / 0 | 1 | 292 at 4K | 4.15 | Glass doors/dividers/windows, glass materials, crates, waste bin, desks/shelves. Sci-fi styling, so use it selectively. |
| Watermills | 1.86 GB | 448 | 80 | 1,409 / 75,606 | 0 | 80 / 0 | 80 | mostly ≤2K | 4.26 | Lake/pond/riverbank water materials (`MI_Riverbank_Pond`, `MI_PondScum`), brick walls, buckets |
| EnvironmentPack1 (Infinity Blade) | 1.50 GB | 624 | 202 | 830 / 44,367 | 0 | 197 / 13 | 0 | ≤2K | 4.23 | Fantasy. Grass clumps and ivy only. |
| TMSportsEquipmentPack2 | 1.41 GB | 386 | 111 | 6,560 / 86,408 | 0 | 111 / 0 | 107 | 81 at 4K | 4.27 | **Drinking-water fountains** (2), water vending machine, benches (gym style), fitness equipment for the fitness station |
| Geometry | 1.29 GB | 78 | 10 | 1,999 / 15,685 | 9 | 1 / 9 | 0 | — | 5.0 | Ground/moss/sand meshes |
| ModularBuildingSet | 0.71 GB | 318 | 137 | 72 / 1,840 | 0 | 126 / 0 | 0 | ≤2K | unversioned | Storefront frames/doors/interiors, window dividers, roof trims, store signs, glass materials. Western storefront style. |
| FreeFurniturePack | 0.66 GB | 195 | 44 | 1,790 / 23,392 | 0 | 43 / 12 | 0 | 42 at 4K | 4.18 | Chairs, sofas, tables, cupboards, lamps (residential) |
| StarterContent | 0.64 GB | 268 | 50 | 478 / 5,178 | 2 | 32 / 10 | 0 | 2K | — | Basic materials, props |
| PN_OpenWorldFoliage | 0.20 GB | 91 | 40 | 89 / 253 | 0 | 40 / 0 | 40 | ≤4K | 4.19 | Low-poly grass and flowers (mobile-friendly) |
| Paragon (Greystone, Sevarog, Sparrow, SunWukong) | 3.6 GB | — | — | — | — | — | — | — | 4.19–5.3 | Characters, not relevant |
| VehicleTemplate / Vehicles | small | — | — | — | — | — | — | — | 5.0–5.3 | SportsCar (vehicle lab). Do not move. |
| Tricity_UT | 0.01 GB | 651 | 625 | — | — | — | — | — | 5.3 | Generated roads/greybox. 14 greybox MIs including `MI_Greybox_Water`. |
| **Scene_RoadsideConstruction** | 4.5 GB | 459 pkgs | — | — | — | — | — | — | **5.4** | **Not loadable** (`04_`). Contents by name: concrete barriers, metal barricades, cones, delineators, storm drain, granite drain, curb sets, bollard, cobblestone set, sign posts, rusty sheets, cement bags, shrub set. |

## 3. Imported packs in `F:\pro1\pro\MyProject7` (UE 5.3, separate project)

| Pack | Disk | Assets | Static meshes | Tris med / max | Simple coll. | Textures | Saved with | Sukhna relevance |
|---|---:|---:|---:|---|---:|---|---|---|
| ProceduralBuildingGenerator | 0.71 GB | 774 | 262 | 426 / 7,662 | 235 | 80 at 2K, 5 at 4K | 4.22 | Modular "slums" walls/windows/railings, `SM_Streetlight` (17 m tall), concrete with mesh-paint water, water splash/foam materials, glass masters. Useful for **Indian informal edges** (stalls, back walls). |
| Venice_fast_building | 0.73 GB | 589 | 262 | 320 / 7,492 | 181 | 64 at 2K | 4.24 | **Forged railings** (10 variants), balustrades, canal railing + pillars, brick fences, awnings (10 MIs), store-front awning, bench, maple trees, `M_Water` |
| TokyoStylizedEnvironment | 0.64 GB | 526 | 154 | 94 / 5,298 | 111 | 40 at 2K, 28 at 4K | 5.2 | `SM_StreetLight01/02`, bollards, barriers, cones, fences, bench, curved window walls, glass door. **Stylised** art style that doesn't match. Use for blocking only. |
| PlantsPack | 0.36 GB | 98 | 70 | 1,600 / 3,752 | 58 | 4 at 8K, 2 at 4K (atlases) | unversioned | Grass A–C, large flower patches, cliff |
| Megascans | 1.93 GB | 262 | 59 | 2,881 / 9,058 | 0 | 150 at 2K | 5.0 | **Metal guardrail kit**, modular safety rail kit, modular arches/pillars, building door/window kits, road surfaces (Fine American Road, Rough Asphalt, Marked Rough Road), stone pavement, decorative stone tiles, Roman stone floor |
| ModularBuildingSet, StarterContent, Characters | — | — | — | — | — | — | — | Same products as in amityhorror |

Importing these into amityhorror: use **Migrate** from the MyProject7 editor (Content Browser → Asset Actions → Migrate) to `D:\uegame\amityhorror\Content`, which keeps references. Never copy files by hand. Avoid duplicates of ModularBuildingSet/StarterContent, which already exist.

## 4. Downloaded, not imported: Megascans (Bridge) library

`C:\Users\Tushar Yadav\Documents\Megascans Library\Downloaded\UAssets\<id>\Tier2\` holds 214 assets (11.9 GB). Every asset has `<id>.json` metadata and a JPG preview. These are prepared **UE packages** (Tier2 = 2K "medium"), saved with UE 5.0, so they are 5.3-compatible. Breakdown: 97 3D assets, 88 surfaces, 20 decals, 7 3D plants, 1 MetaHuman preset. Full list: `data/megascans_library.json`.

Most relevant for Sukhna (id → name, physical size from metadata):

| Need | Assets |
|---|---|
| Parking markings | `vclldh3cw`, `vclldhacw`, `vclldhqcw` Painted Parking Lines. `ukpnbdon` No Parking Sign (decal). `ukppegsew` Painted Handicapped Sign. `uknkefiqx` Parking Road Sign (0.62 m). |
| Kerbs and paving | `vlmibax/vlmibdb/vlmibdt/vlmibey` Concrete Curb (0.30 m). `vlxjbdd` Patterned Concrete Pavers. `ug4kbdus` Stone Pavement. `xl3jadjqx`/`xlqjcg0qx` Urban Street Pavestone Gray/Red. `wirkdfrn` Chip Seal Pavement. `wfxjchj`/`wlrvaf3` Concrete Pavement. |
| Roads | `vgdlejpew`/`viciaalew` Fine Road. `sjfnch0a`/`sjfnefxa` Fine American Road. `vlpqdf1` Rough Asphalt. `vh1lbhqs` Marked Rough Road. Road line decals (`ve3*`, `vh1oehbs`, `vh2neie`, `senrcul`, `vixpceh`). `riyp2ep2` Asphalt Patch. `vh3odgzo` Asphalt Crack. |
| Restaurant floors/walls | Marble: `vichbctv`/`vjhmchyv`/`vjhmcjkv` Patterned Marble Tiles, `ufojbixl` Arabescato, `wjpkcfqv` Travertino Giallo, `wehpdbiv` Nero Tunezia, `uicxacil`/`wgildgjv`/`wlhkfhqv` Verde marbles. `vhqjefn` Old Ceramic Tiles. `xephfh3` Stained Patterned Floor. Wood: `viriagk`/`wdipfjw`/`whnfeb2` Wooden Floor, `wckqdbvs`/`wczjegqs`/`whnfbg3` planks, veneers (teak/walnut/mahogany/ash/oak). |
| Concrete structure | `ujkgddqva` Concrete Pillar (1.04 m). `ukmifdmva`/`uknlcbaqx` Concrete Ceiling Beam (3.5 m). `uknjfevga` Concrete Stairs (3.15 m). `uf0nbats` Concrete Facade. `ugsifevlw` Concrete Block Wall. `ugxkfj0dy` Stained Concrete Wall. `vi4idez` Worn Concrete. |
| Barriers and street | `uh5gcflfa` Metal Guardrail Kit (4.67 m) + ends. `wmnoef3dw`/`wmnodgtdw`/`wmnoefhdw` Safety Rail. `ubitfhtfa`/`vksrdes` Concrete Barrier. `vgkxdhk`/`vgledec` Metal Barricade. Traffic cones (6). Delineator posts. `viysfij` Construction Barrel. |
| Vegetation | `wiljearqx` **Kikuyu Grass** (widely used lawn grass in north India; regional suitability INFERRED). `xdkgfgtqx` **Leptadenia** shrub (arid South Asian shrub). `xjfgdhaqx` Xeric Grass. `vlkhcbxia` Wild Grass. `wlykecdia` Cotton Grass. `uddmcgbia` Thatching Grass. |
| Shore and ground | `xflsfcd`/`xfgpdii` Dry Sand. Gravel grounds. `viudajm` Weedy Dry Soil. `viudbey` Gravel Road. `vjdqcba` Rocky Ground. `we1jdig` Beach Rock Formation. |

Import route: in UE 5.3, Bridge → Local → add to project, or Migrate from a project that already has them. Several of these are already imported in `/Game/Megascans` (e.g. pavestones, curbs, cones, guardrails).

## 5. Other local sources

| Source | Content | Usable? |
|---|---|---|
| `C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\ParagonSevarog` (1.4 GB) | Paragon character | Not relevant |
| `C:\Users\Tushar Yadav\Downloads\castle_floor_stone_tdblbcyt_4k.zip` (92 MB) + `_ue_high.zip` (83 MB) | Megascans "Castle Floor Stone" 4K raw JPG maps (AO, BaseColor, Bump, Cavity, Displacement, Gloss, Normal, Roughness, Specular) | Yes, as raw textures (European castle stone, so of limited relevance) |
| `D:\uegame\amityhorror\Content\*.png/jpg/avif` | Amity logos, grass carpet JPG, basketball court AVIF | Logos are trademarked. The rest are not relevant. |
| `D:\uegame\amityhorror\refference images\ingame` | Project reference images | Not reviewed for Sukhna |
| Other UE projects | `F:\pro1\pro\MyProject4` (18.4 GB: EuropeanBeech, Megascans, Paragon, STF), `F:\pro1\MyProject2/3`, `F:\pro1\pro\MyProject3/5` (VehicleTemplate, Track), `C:\New folder\…\khannakiller` etc. (UE 4.23) | Duplicates of content already in amityhorror. Nothing new for Sukhna. |
| `D:\uegame\amityhorror-mp-repo`, `-mp-worktree` | Antigravity multiplayer repos | **Not inspected or touched** (another agent's work) |
| Installed engines | Only `C:\Program Files\Epic Games\UE_5.3` (plus RealityCapture) | No 5.4+ editor to export Roadside Construction |

## 6. Licensing (to verify in the Epic/Fab account)

No licence files were found next to the packs, and the local Fab cache is empty. General terms, **to be confirmed per listing**:

* Unreal Marketplace / Fab content acquired for Unreal Engine is typically under the Epic Content License (or Fab Standard License): use in UE products is allowed, and redistributing the raw assets is not. Applies to AutomotiveBridgeScene, TMBackyardPack2, TMSportsEquipmentPack2, STF, Watermills, EnvironmentPack1, FreeFurniturePack, ModularBuildingSet, Venice_fast_building, ProceduralBuildingGenerator, TokyoStylizedEnvironment, PlantsPack, EuropeanBeech.
* Megascans: acquired under Quixel / Fab terms. Check the account for each asset's licence state.
* Paragon and Starter content: Epic-provided for UE projects.
* OSM data: ODbL 1.0 (attribution). Commons photos: per-file CC licences (`02_`).

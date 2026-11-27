# 15 · Asset Gap & Acquisition Decision Report

This report consolidates our verified local asset audit (`D:/uegame/amityhorror`, `F:/pro1/pro/MyProject7`, local Quixel Bridge Library `214` Tier2 packages, and `VaultCache`) into an explicit, zero-fabrication gap matrix. **No assets have been downloaded or purchased.** Every acquisition item below requires explicit user approval.

---

## 1. Summary Status of Local vs. Missing Content

| Category | Usable Right Now in `amityhorror` (Zero Effort) | Locally Available via UE Migrate / Bridge Add (Zero Download!) | Broken / Incompatible | Genuine Missing Gap (Requires Approval) |
|---|---|---|---|---|
| **Landscape Ground Textures (10 Layers)** | **10 / 10 layers covered!** (`Megascans` 2K + `Megascans_2K` grass, dry grass, dirt, mud, clay, sand, gravel, rock cliff, swamp/riverbed, concrete pavement) | Bridge `viudajm` (Weedy Dry Soil), `xfgpdii` (Dry Sand), `vjdqcba` (Rocky Ground) | Icelandic 8K volcanic sets (wrong biome — exclude) | Tilled North-Indian farmland furrow texture (P1 polish; currently approximated via `11_Soil_pftlE20` + procedural furrows) |
| **Lawn, Wild & Dry Grasses** | `PN_OpenWorldFoliage` (`40` low-poly mobile meshes), `Megascans` `Thatching_Grass_uddmcgbia` (`20` vars), `STF` grass/wheat (`SM_GrassGroup*`, `SM_WeathGroup*`), `Watermills` grasses/ferns (strip collision!), `Automotive` weeds | **Bridge `wiljearqx` (Kikuyu Grass)**, **`xjfgdhaqx` (Xeric Grass)**, **`vlkhcbxia` (Wild Grass)**, **`wlykecdia` (Cotton Grass)**; `MyProject7/PlantsPack` (`SM_Grass_A/B/C`, `66` flowerbeds) | — | **NONE for Milestone M6!** Full coverage already on disk. |
| **Shrubs, Bushes & Hedges** | `STF/SM_bush01`, `SM_grass_bush01..04`, `StarterContent/SM_Bush` | **Bridge `xdkgfgtqx` (Leptadenia — native South Asian arid shrub!)** | `Scene_RoadsideConstruction` shrub set (UE 5.4 — unloadable) | Clipped Indian urban median hedges (Bougainvillea, Duranta, Oleander) — **P2 Gap** |
| **Trees (North Indian Species)** | Stand-ins ONLY: `STF/SM_green-tree01..02` (2 vars, mobile-safe), `EuropeanBeech` (Win stand-in only, non-native, heavy), `STF/Pines` (Shivalik hills only) | Stand-ins ONLY: `MyProject7/Venice_fast_building` (`SM_maple_tree_001..015`, 4k tris, 4 LODs) & `PBG/SM_Aspen_Tree_01` (4.4k tris) | — | **CRITICAL P1 GAP: Zero native Indian trees on disk!** (Neem, Peepal, Banyan, Ashok, Amaltas, Gulmohar, Eucalyptus/Safeda, Shisham) |
| **Riverbank & Aquatic Flora** | Stand-ins: `STF/SM_WeathGroup01..02`, `Watermills/SM_Fern01..04` | Bridge `wlykecdia` (Cotton Grass) | — | **P1 GAP:** North Indian riverbank reeds (*Sarkanda* / *Typha* cattails) & emergent aquatic sedges |
| **Agricultural Crops** | Stand-in: `STF/SM_WeathGroup01..02` | — | — | **P1 GAP:** Low-poly Punjab wheat/paddy/sugarcane crop strip HISM meshes |
| **Water Materials & Textures** | Normal/foam/scum texture sources in `Watermills`, `STF`, `TMBackyardPack2` | Foam/splash textures in `MyProject7/ProceduralBuildingGenerator` | Legacy UE 4.x planar-reflection masters (do not reuse shaders directly) | Build fresh LWC-safe `M_TricityWater_SLW` + `M_TricityWater_Mobile` in UE 5.3 (engineering task, no external asset needed) |
| **Bridges, Culverts & Retaining Walls** | Megascans `River_Stone_Wall_vfvkdcto`, `Concrete_Pavement_*`, `AutomotiveBridgeScene` concrete walls/railings | Bridge `uf0nbats` Concrete Facade, `ugsifevlw` Block Wall, `uh5gcflfa` Metal Guardrail Kit | `Scene_RoadsideConstruction` storm/granite drains, barriers (UE 5.4 — unloadable) | **P1 GAP:** Modular Indian concrete culvert headwall & nala bridge parapet/pier kit (procedural greybox mesh works for M6 lab!) |
| **Rocks & Tree Bark** | `Megascans_2K` mossy granite rocks, logs, stumps, branches; `STF` cliff rocks | Bridge `vjdqcba`, `wgouein`, `we1jdig` | Megascans 8K Icelandic lava rocks (exclude) | **P2 GAP:** Shivalik sedimentary sandstone/shale rock set & Indian tropical tree bark collection |

---

## 2. Prioritized Acquisition & Migration Plan

### Tier P0 — Zero External Downloads (Actionable Locally With User Approval)
These assets are **already on this PC** and make `Tricity_TerrainLab` (Milestone M6) immediately rich and mobile-safe without downloading anything:
1. **Add 5 Local Quixel Bridge Plants + 1 Soil** (from `Documents/Megascans Library`, UE 5.0 Tier2 → 5.3 compatible):
   - `wiljearqx` (Kikuyu Grass — North Indian lawn grass)
   - `xdkgfgtqx` (Leptadenia — native South Asian arid shrub)
   - `xjfgdhaqx` (Xeric Grass)
   - `vlkhcbxia` (Wild Grass)
   - `wlykecdia` (Cotton Grass)
   - `viudajm` (Weedy Dry Soil)
2. **UE-Migrate Selected Folders From `F:\pro1\pro\MyProject7`** (via Editor `Asset Actions → Migrate`, never raw copy):
   - `/Game/PlantsPack` (grass A–C + seasonal flowerbeds)
   - `/Game/Venice_fast_building/Meshes/Vegetation/SM_maple_tree_001..005` + `SM_tree_grille` (lightweight 4k-tri mobile-safe broadleaf stand-in trees)
   - `/Game/ProceduralBuildingGenerator/Meshes/Foliage/SM_Aspen_Tree_01` (tall slender stand-in for Eucalyptus/Ashok)

### Tier P1 — High-Impact Regional Authenticity Gaps (Requires User Approval Before Download/Purchase/Authoring)
| Gap ID | Needed Asset Pack / Custom Creation | Target Tricity Use | Recommended Route |
|---|---|---|---|
| **GAP-01** | **North Indian / Subtropical Broadleaf Tree Pack** (Neem, Peepal/Ficus, Banyan, Amaltas, Gulmohar, Ashok, Eucalyptus — 4 LODs + impostor billboard, `<= 15k` tris LOD0 Win / `<= 4k` LOD1 Android) | Mohali streets, Chandigarh sector avenues, Sukhna promenade, parks | Fab/Marketplace Indian/Subtropical tree pack (UE 5.3 compatible!) OR custom SpeedTree/Blender species kit |
| **GAP-02** | **Riverbank Reeds & Wetland Flora** (*Typha* cattails, *Sarkanda* tall cane grass, water-margin sedges — `< 1k` tris, 3 LODs) | Sector 82A river (`way/323889771`), Sukhna Lake natural NE shore, Ghaggar/Patiala Ki Rao | Fab Megascans 3D plants (UE 5.3 Tier2) or lightweight custom foliage cards |
| **GAP-03** | **Punjab Farmland Crops & Tilled Furrow Surface** (low-poly wheat/paddy strip HISM + 2K tilled soil albedo/normal/ORD) | Mohali/Panchkula periphery agricultural polygons | Custom Blender low-poly strips + procedural/scanned 2K soil texture |
| **GAP-04** | **Modular Indian Culvert & Bridge Kit** (concrete box culvert headwalls, painted concrete bridge parapets with red/white reflectors, pier columns) | River/nala crossings (`way/323889771` & future canals) | Procedural GeometryScript kit (zero external purchase needed) textured with local Megascans concrete |

### Tier P2 — Future Polish (Sukhna & Panchkula Foothills)
- **GAP-05:** Flowering Indian clipped hedges (Bougainvillea, Duranta, Oleander) for sector roundabouts and boulevards.
- **GAP-06:** Shivalik sedimentary sandstone/pebble cliff & scree meshes (replacing Icelandic lava rocks).
- **GAP-07:** Tropical/Indian tree bark collection (Peepal, Neem, Eucalyptus peeling bark) if authoring custom SpeedTree/Blender trees.
- **GAP-08:** `Scene_RoadsideConstruction` recovery (re-download individual UE 5.3 Megascans storm drains/barriers from Fab, since the local copy is UE 5.4 and unloadable).

# 04 · Asset compatibility (UE 5.3.2, Windows, Android)

## 1. Engine-version compatibility (VERIFIED from package headers)

UE 5.3.2 loads packages saved by **4.x through 5.3** and upgrades them on load. It **cannot** load packages saved by a newer engine.

| Saved with | Packs | Verdict |
|---|---|---|
| 4.15–4.27 | StarterBundle (4.15), STF (4.17/4.18), FreeFurniturePack (4.18), PN_OpenWorldFoliage / ParagonSevarog (4.19), ProceduralBuildingGenerator (4.22), EnvironmentPack1, Megascans_2K/4K (4.23), Venice_fast_building (4.24), AutomotiveBridgeScene (4.24/4.25), Watermills (4.26), TMBackyardPack2, TMSportsEquipmentPack2 (4.27) | ✅ Loads. Resave after migration to avoid repeated upgrade cost. Check old materials for deprecated nodes (see §4). |
| 5.0–5.3 | Megascans (5.0–5.3), Bridge library Tier2 (5.0), EuropeanBeech (5.1), Geometry (5.0), TokyoStylizedEnvironment (5.2), VehicleTemplate, Paragon (5.3) | ✅ Loads |
| unversioned (`?`) | ModularBuildingSet, PlantsPack, StarterContent | ✅ Already loading in UE 5.3 projects (registry audit succeeded) |
| **5.4** | **Scene_RoadsideConstruction (459/459 packages)** | ❌ **Not loadable.** The UE 5.3 registry skipped every package (0 entries in `audit_amityhorror.jsonl`). |

### Scene_RoadsideConstruction: what to do

* **Do not** edit headers, downgrade versions, or try to force-load. That corrupts data.
* Leave the folder where it is (it does no harm), and do not reference it.
* **Recovery options**, in order of preference:
  1. Almost every asset name is a Megascans asset (`Urb_Roa_*`, `Urb_Str_*`, `Ind_Con_*`). Get the **same Megascans assets via Fab in a 5.3-compatible format** (UE 5.3 download, or FBX + texture download) and import them. Several equivalents already exist locally: guardrails, cones, barricades, concrete barriers, curbs, cobblestone (`03_` §4).
  2. Install UE 5.4+ side by side (≈ 60 GB). Open a scratch project, add the sample, **Export** meshes as FBX and textures as TGA/PNG (Asset Actions → Export), then re-import into 5.3 and rebuild the materials from the master materials in `11_`.
  3. Re-download the pack from Fab, choosing UE 5.3 compatibility if the listing offers it.

## 2. Reuse matrix by pack

Legend: **Direct** = migrate and use as-is. **Mesh only** = keep geometry, rebuild/retexture materials. **Texture only** = harvest textures. **Reference** = blocking or reference use only. **No** = don't use for Sukhna.

| Pack | Reuse | Why | Windows | Android |
|---|---|---|---|---|
| Megascans (project + Bridge, 2K tiers) | Direct | Photoreal, scale-correct (physical size in metadata) | ✅ | ✅ at 1K with LODs. Nanite meshes need fallback LODs. |
| Megascans 8K materials (370 textures) | Texture only, downsized | 8K is excessive at runtime. Set Max Texture Size 2048 (hero 4096) and LODBias. | ✅ after downsizing | ❌ at 8K, ✅ at 1K |
| AutomotiveBridgeScene | Direct (street kit and decals) | Concrete bench, lamp, trash can and decals fit a civic promenade | ✅ | ⚠ Decals cost fill rate. Limit them on mobile. |
| TMBackyardPack2 | Direct (sunshades, deck chairs, planters) | Outdoor café seating. High-poly (sunshades 39–78k tris), so build LODs. | ✅ | ⚠ Needs LOD reduction |
| TMSportsEquipmentPack2 | Direct (water fountains, fitness gear) | Fitness station and drinking water exist in OSM | ✅ | ⚠ |
| Venice_fast_building | Mesh only | Forged railings and balustrades are good shapes. Swap European textures for painted MS or concrete. | ✅ | ✅ (low poly) |
| ProceduralBuildingGenerator | Mesh only / Reference | Concrete "slums" pieces suit informal back-of-house areas. The building-generator BPs (4.22) may need fixes. | ✅ | ✅ |
| ModularBuildingSet | Mesh only | Storefront frames and window dividers. Western detailing, so retexture. | ✅ | ✅ |
| TokyoStylizedEnvironment | Reference only | Stylised art direction clashes with photoreal | — | — |
| StarterBundle | Mesh only, selective | Glass doors/dividers are usable. Sci-fi styling elsewhere. | ✅ | ✅ |
| FreeFurniturePack | Direct for interiors | Residential furniture. Restaurants need commercial furniture (gap). | ✅ | ✅ |
| Watermills, STF water materials | Reference / texture only | Old materials (4.17–4.26). Use as normal-map sources and ideas. The water system is rebuilt (`05_`). | ⚠ | ❌ planar reflection |
| EuropeanBeech | Reference / stand-in | Very heavy (up to 439k tris, 8K textures) and not a regional species | ⚠ | ❌ |
| PlantsPack, PN_OpenWorldFoliage, STF foliage | Direct for ground cover | Generic grasses and flowers | ✅ | ✅ (PN is very light) |
| Paragon, EnvironmentPack1, Characters | No | Fantasy or characters | — | — |
| Scene_RoadsideConstruction | No (until recovered) | UE 5.4 | — | — |

## 3. Extraction workflows (no newer-version packages involved)

| Goal | Workflow |
|---|---|
| Move assets between local UE 5.3 projects | Source project Content Browser → select folder → Asset Actions → **Migrate** → target `Content/`. Keeps dependencies and paths. |
| Get raw meshes or textures out of a UE package | Editor → right-click asset → **Asset Actions → Export** (StaticMesh → FBX/OBJ, Texture → TGA/PNG/EXR). Requires the package to load, so it only works for ≤ 5.3 packages. |
| Raw Megascans zips (e.g. `castle_floor_stone_tdblbcyt_4k.zip`) | Import the JPGs as textures (BaseColor sRGB. Normal as `TC_Normalmap`. Pack Roughness/AO/Displacement into one ORD texture with sRGB off) and instance the Megascans master or the project master `M_Surface_Master` (`11_`). |
| Bridge library (`Documents\Megascans Library`) | Bridge → Local → Add to project (UE 5.3 plugin). Or Migrate from `/Game/Megascans` where already imported. |
| Commons photos | Reference only. Do not import them as textures (CC BY-SA would bind the derived asset). |

## 4. Material reconstruction needed

| Source | Issue | Action |
|---|---|---|
| 4.15–4.24 packs (StarterBundle, Venice, ProceduralBuildingGenerator, Automotive) | Many unique materials with no shared master. Old specular workflow in some. | Re-point to `M_Surface_Master` / `M_Prop_Master` instances. Keep only textures. |
| Megascans 4.23 (`*_4K_inst`) | Old MS preset parents | Re-parent to current `MSPresets` masters or the project master |
| STF / Watermills water | Planar reflection plus a pre-Single-Layer-Water model | Replace with the new water system |
| Glass (11+ different glass masters) | Inconsistent | One `M_Glass_Master` (translucent, plus a cheap "opaque glass" variant for mobile and distant LODs) |

## 5. Platform suitability rules (apply when migrating)

| Rule | Windows | Android |
|---|---|---|
| Texture cap | Hero 4K, props 2K, tiling 2K | 1K (hero 2K at most), ASTC |
| Nanite | Allowed for rocks and hero statics | Not supported, so every Nanite mesh needs fallback/LOD settings |
| Triangles per prop | ≤ 20k LOD0 (furniture), ≤ 80k hero | ≤ 5k LOD0 |
| Translucency | Glass, water | Minimise. Prefer opaque or masked glass on distant LODs. |
| Collision | Simple primitives for all props. Complex-as-simple only for terrain and walkable decks. | Same |
| Foliage | HISM / foliage instances, WPO wind distance-limited | Billboards beyond 50 m, no WPO |
| Lighting | Lumen | Static or baked, or the mobile forward renderer |

Measured gaps from the audit: Megascans (project) has **0 of 232** meshes with simple collision, and only 83 with multiple LODs. Collision and LODs must be generated on import. AutomotiveBridgeScene has 1 of 84 multi-LOD meshes, so it also needs LOD generation for mobile.

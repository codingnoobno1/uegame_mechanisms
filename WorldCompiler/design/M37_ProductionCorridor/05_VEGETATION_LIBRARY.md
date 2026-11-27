# 05 — Vegetation library (real availability only)

Audit: `WorldCompiler/m37/probe_assets_ue.py` → `m37/data/M37_ASSET_AUDIT.json` (LODs, LOD0 tris, Nanite, bounds, materials, collision for 140 meshes) + look-dev captures (`D:\uegame\amityhorror_build\M37\lookdev\`, contact sheets `_sheet0..2.jpg`). All paths below VERIFIED to exist on disk.

## Real Chandigarh roadside species (research summary, confidence noted)
Chandigarh's road hierarchy plants different species per road class; commonly cited avenue/green-belt trees include neem, arjun, jamun, peepal, banyan, amaltas, gulmohar, kachnar, sheesham, silver oak, royal palms and bottle palms, with bougainvillea, tecoma and hibiscus as flowering shrubs and trimmed hedges (Murraya/Duranta/Clerodendrum) in medians. **Which species line Purv Marg between the sector-road crossing and Tribune Chowk is UNVERIFIED** (no licence-clean photo; Street View studied only conceptually, never extracted). Everything planted in M3.7 is therefore a labelled stand-in (`PLACEHOLDER_SPECIES`) and the real species are requested (`TricityAssetExchange/requests/m37_production_corridor_requests.json`).

## Library used (exists in the project)
| Key | Class / role | Size (m) W×D×H | LOD0 tris | LODs | Nanite | Material | Source / licence | Status |
|---|---|---|---|---|---|---|---|---|
| PN_grass_01/02_* (15 meshes) | grass clumps (maintained / roadside / tall) | 0.47–0.90 × 0.5–0.86 × 0.42–0.82 | 32–253 | 4 | no | MI_OpenWorldFoliage + ColorExamples MI_freshGreen / MI_weathered | PN OpenWorldFoliage (UE marketplace) | production-usable grass (temperate look) |
| PN_flower_04/06 | wildflowers | 0.1–0.46 wide, 0.34–0.48 | 18–54 | 4 | no | same | PN | sparse use |
| STF_GrassGroup01/02/03 | sparse/tall grass | 0.35–0.44 wide, 0.32–0.87 | 152–365 | 4 | no | MI_grass_master_inst_* | STF LandscapePro (marketplace) | usable |
| STF_grass_bush01–04 | unmaintained tussocks (mid tier) | 1.2–1.6 × 1.1–1.4 × 1.0 | 1,398–2,040 | 4 | no | grass_bush + billboard LOD | STF | usable |
| STF_PlantGroup01, STF_LargePlant | broadleaf weeds | 0.28–0.63, 0.27–0.60 | 27–143 | 2–4 | no | MI_grass_master_inst_plants | STF | usable |
| AB_Weeds_05 | small weed | 0.11 × 0.08 × 0.14 | 542 | 1 | no | MI_GreenHerb | Epic AutomotiveBridgeScene | usable (Weeds_01–04 rejected: 2.8–6.3k tris each) |
| STF_clover01–03 | low ground cover | 0.4–1.1 wide, ≤ 0.03 | 72–84 | 1 | no | MI_clover_mat_Inst | STF | usable |
| STF_bush01 | shrub + hedge shell | 0.97 × 1.07 × 1.24 | 4,293 | 3 | no | bush leaves + bark | STF | generic shrub (not a Chandigarh species) |
| STF_WeathGroup01/02 | roadside shrub/weed mass | ~1.1 × 1.2 | 488–1,002 | 3 | no | plants master | STF | usable |
| STF_NettleGroup01/02 | yellow-flowering stand-in | 1.1–1.3 × 1.2–1.4 | 579–1,012 | 4 | no | nettle master | STF | PLACEHOLDER (not bougainvillea/tecoma) |
| STF_green_tree01/02 | broadleaf tree | 7.6×8.8×7.4 / 7.3×7.9×9.1 | 15,872 / 20,977 | 5 | no | tree masters | STF | PLACEHOLDER_SPECIES (temperate broadleaf) |
| EP1_Oak (+canopy) | broadleaf tree | 11.8 × 9.1 × 9.6 | 2,498 + 436 | 1 | no | M_OakTree / leaves | EnvironmentPack1 | PLACEHOLDER_SPECIES, single LOD (cost) |
| SukhnaRealism hedge A/B, palms | old placeholders | — | 240–384 | 1 | no | opaque vertex colour | project | **not used** (low-poly geometric look) |
| EuropeanBeech (17 meshes) | trees | 4–48 m tall | 25k–960k | 4–7 | **yes** | masked | Epic sample | **rejected**: Nanite masked foliage, 0.1–0.96 M tris, not a local species |
| PN ferns, STF pines, dead trees | — | — | — | — | — | — | — | rejected: wrong biome |

Counts against the brief's targets: trees **3 usable archetypes** (target 6–10 + 3–5 variants for frequent species) — **shortfall, requested**; shrubs 4 (target 5–8); hedges 1 procedural + 0 assets (target 3–5) — shortfall; ground cover/grass 8 archetypes from 30+ meshes (target 4–8) — met; flowering shrubs 1 stand-in — shortfall.

## Placement constraints and geographic profile per class
| Class | Constraints (profile) | Shadows | Collision |
|---|---|---|---|
| grass / ground cover | 0.10–0.20 m from any paving, outside building footprints +0.4 m, not in water | off | none |
| shrubs | 1.0 m from paving, 5–80 m band, clustered | on | none |
| avenue trees | V4 verge anchors (9 m spacing, 8 % deterministic skip), ≥ 1.2 m from paving; height 8–11 m | on | none (placeholder) — trunk capsules requested with real trees |
| grove trees | 14–300 m from paving, 7 m minimum spacing (Poisson), parks/roadside/far | on | none |
| median hedge | see 08 | on | none (inside the median kerbs; median kerb collision is the road's) |
Geographic profile: `ENV_CHD_V2_AVENUE` (Chandigarh V2 avenue). Other profiles (sector roads, Mohali Airport Road, Panchkula) are not authored yet.

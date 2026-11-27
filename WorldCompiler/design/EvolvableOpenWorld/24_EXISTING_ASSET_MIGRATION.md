# 24 · Migration of existing Phase 3A and project assets (W28)

Matrix: `contracts/existing_asset_migration_matrix.json`. Principle: **minimum migration**; nothing is regenerated wholesale; the user's
Amity assets are `locked_manual`.

| Component | Decision | Why / how |
|---|---|---|
| 1,370 corrected footprints | reuse unchanged | geographic truth, stable IDs |
| Compiled_v2 foundations (1.2.0) | reuse unchanged | checksums verified 2026-11-26; feeds `z_floor_m` |
| Phase 2.5 allocation | metadata extension | → `category_proposed` (FICTIONAL) + class |
| 63 pilot exteriors | metadata extension now; package separation when upgraded | exterior-only assets already fit B1/B3 exteriors |
| **3 enterable pilot buildings** | **interior extraction** | LOD0 holds `Interior`/`Floor`/`Stair` sections (validate report) → regenerate LOD0 without them + `L_INT_<id>` levels from the same `arch_kit` parts; LOD1–3 unchanged |
| Facade atlas + `M_OWS_FacadeFar_v2` | reuse unchanged | shared far material (verified) |
| 43 construction buildings | reuse unchanged (B7) | |
| 155 context massing cells | complete replacement by HLOD/R3 later | non-production stand-ins |
| PG_001 shell + kit + interior level | reuse + metadata extension | already split; add aperture contract from its openings table |
| PG room-capacity solver | selective rebuild (data) | clearance + one-bed rule (doc 11) |
| Sukhna maps | reuse unchanged | Antigravity-owned hero map |
| `Tricity_Master` (WP 256/768, template HLODs) | do not touch | production, Antigravity |
| User's Amity hand-built assets | reuse unchanged, `locked_manual` | landmark zone B5 |

## Do current meshes block independent updates?
| Mesh | Embeds | Blocks? |
|---|---|---|
| pilot exteriors (non-enterable) | facade, roof, balconies, tanks, signage, boundary wall in one mesh | only for storefront/gate-only upgrades → split `_Site` mesh when that building is upgraded |
| enterable pilot buildings | partitions, slabs, stairs in LOD0 | **yes** → extraction (above) |
| PG_001 | furniture in interior level; doors/windows as kit instances | no |
| construction | stage geometry | no |

## Minimum migration (first step after approval)
1. ✅ Version registry seeded from `manifest.json` + `validate_report.json` (data only) — done 2026-11-26 (doc 17).
2. ✅ Aperture contracts for the 3 enterable pilot buildings + PG_001 — done 2026-11-26 (doc 12), all validated.
3. ✅ Interior extraction for the 3 enterable buildings — **done 2026-11-26** (approved by the user):
   - generator split: `arch_kit.Building.build()` = shell (envelope, inner faces of external walls, ground slab); `build_interior()` = partitions,
     upper slabs, stairs, shop counter. Shell triangles: PG 8,214 → 6,834 (+1,380 interior), house → 5,274 (+720), shop → 1,716 (+40).
   - run `ows-20261126-035943-int`: 6/6 assets (3 shells + 3 `SM_INT_*`) staged, validated after reload, promoted; 3 levels
     `/Game/Tricity_UT/OWS_Phase3A/Interiors/L_INT_<id>` (interior mesh + interior lights); pilot map: 10 baked interior lights removed,
     3 `ATricityBuildingInterior` streamers added; reference street rebuilt map-only with 3 streamers.
   - runtime (`verify_20261126_0359_extract`): interiors load at 4–22 m and unload beyond 60 m, all loads `ok`; walks W1 PG, W2 house, W3 shop **all PASS**
     (house needed its boundary-wall gate modelled open — a closed bar gate blocked the walk).
   - registry: EXT PG 1.1 / house 2.1 / shop 1.1, INT 1.0 (separate level) each; change registry logs the three extractions.
Everything else migrates lazily when touched.

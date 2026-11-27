# 07 · City skyline system (W6)

Registry: `contracts/skyline_registry.json` (19 landmarks + Shivalik ridge entry).

## Visibility significance
| Class | Typical item | Visible to | Representation beyond HLOD range |
|---|---|---|---|
| V0 | kiosk, shed, house | ≤ 300 m | none (HLOD L1 only) |
| V1 | 3–4 floor PG/SCO row | ≤ 1.5 km | HLOD L1/L2 |
| V2 | 6–12 floor apartment, mall block, campus | ≤ 5 km | HLOD L2 |
| V3 | tower ≥ 45 m, airport, stadium, Sukhna, major mall | ≤ 15 km | **R1 skyline proxy** |
| V4 | Shivalik ridge | always | **R0 backdrop** |

Assignment rule (proposed): V3 if height ≥ 45 m **or** footprint ≥ 10,000 m² **or** verified landmark of regional importance;
V2 if height ≥ 20 m or a cluster of ≥ 5 towers; nothing under V2 ever gets a separate skyline mesh.
**Heights are unknown for most buildings** (no survey; `height_confidence = UNKNOWN` in the registry). Landmark heights must come from
the landmark registry evidence (RERA/EC filings where cited) or stay UNKNOWN — not invented.

## Are separate skyline meshes necessary?
- **Up to ~5 km: no.** A correctly configured HLOD chain (L1 → L2 with `ParentLayer`) represents V1–V2 buildings; separate meshes would duplicate content.
- **Beyond the HLOD loading range (V3/V4): yes, but tiny.** WP HLODs are themselves streamed by grid range; a tower visible from 10 km
  needs an always-resident proxy. These are **separate low-poly assets** (≤ 200 triangles per tower, atlas material), never copies of exterior meshes.
- Clusters (e.g. Mohali Sector 66–82 towers, Panchkula sector apartments) get **one merged proxy per cluster**, not per tower.

## Rules
1. Skyline proxies live at the building's registry coordinates (ENU → Unreal transform unchanged).
2. A skyline proxy is hidden when the R2 HLOD covering the same building is resident (swap by regional tile).
3. Updating a V3 exterior marks its skyline proxy dirty only if silhouette or dominant colour changed (doc 18).
4. Current status: **no skyline geometry exists**; the 19 landmarks are coordinates + confidence only.

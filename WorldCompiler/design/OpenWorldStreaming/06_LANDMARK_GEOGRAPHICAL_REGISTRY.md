# 06 · Landmark geographical registry (rendering consumer view)

**Ownership:** the geographical compiler (`TricityMasterArchitecture/landmark_coordinate_registry.json`, 19 landmarks, H0 = 299.593 m) owns landmark coordinates and confidence. This package does **not** re-pin landmarks. It adds rendering tiers and records the discrepancies found → `registries/landmark_registry.json`.

## 1. Requested landmarks

| Landmark | Identity (evidence) | Location evidence | In 2 × 2 km region? | Height | Status |
|---|---|---|---|---|---|
| **Amity University Punjab** | project origin; Amity compliance-report coordinate (tricity_regions.json) | origin (0, 0); 101 footprints in r = 230 m exclusion | **yes** | UNVERIFIED | existing campus (mapped footprints) |
| **Marbella Grand** (SRG) | Punjab RERA PBRERA-SAS81-PR0391, "GH Site No. 3, Sector 82 Alpha"; 11.12–11.13 acres | **CONFLICT:** the TMA pin (−598, +1,449) is a Mapcarta locality pin, outside the region. OSM `node/11892007743` (an office whose address reads "Plot no. 59 Near Marbella Grand It City Sector 82A", edit 2024-05-09) sits at **(+478, +600)**, inside the region next to large NE footprints (`ovt_aa48000b…` 571, 624; `ovt_99af533e…` 3,557 m² at 338, 632; `ovt_1f5b8407…` 10,635 m², 37 wings at 222, 724) | **probably yes (UNRESOLVED)** | reported 21–24 floors (~70–75 m), conflicting listings; UNVERIFIED | reported possession 2024 (conflicting) |
| **"Falcon"** → **JLPL Falcon View**, Sector 66A (identification INFERRED; user to confirm) | RERA PBRERA-SAS81-PM0003 (+ tower listings) | TMA pin (−13, +2,024), approximate | no → skyline layer | stilt + 15/16 floors reported (~48–52 m inferred) | inhabited society (TMA) |
| **Mohali Citi Center (MCC)**, Aerocity Block E/F | RERA PC0068/PC0182/PC0238 (MCC, MCC 3, MCC 4); SEIAA EC filing (TMA) | TMA pin (+2,521, −791) | no → skyline/horizon only if visible | G+3/G+4 inferred, UNVERIFIED | phased (TMA) |
| **Airport Road** (200 ft) | OSM `name=Airport Rd`, primary, 4 lanes | `osm_way_335063695`, `osm_way_495585029` cross the region's NE corner | partly | — | open |

Other TMA landmarks visible from the region (skyline-layer candidates): Infosys Mohali 83A (−697, −551, **inside**), Plaksha (−1,213, −1,138), IISER, ISB, Bestech Square, CP67, PCA Stadium, the airport, and Chandigarh/Panchkula landmarks out to 11.5 km.

## 2. Representation levels (PROPOSED)
| Level | Range | Content |
|---|---|---|
| Hero (fictionalized) | 0–300 m | exterior massing true to footprint; **no real interiors or restricted layouts** |
| Medium simplified exterior | 300–1,200 m | LOD2/3-equivalent, baked windows |
| Skyline proxy | > 1,200 m | `HLOD_Skyline_Landmarks` (not spatially loaded), ≤ 20k tris and ≤ 30 draws in total |

- High-rises stay visible further than low-rise houses through the skyline layer and their screen size. Low-rise blocks fall back to HLOD L0/L1.
- Large irregular NE complexes are **not** forced into PG archetypes (07: `irregular_custom` / `apartment_complex`, exact-polygon massing).

## 3. Actions required
1. **User or parcel confirmation of the Marbella GH-3 site** (approval gate item). Until then Marbella is an unplaced skyline candidate, and the NE footprints near (+478, +600) render as neutral exact-polygon massing with no fictional floor count presented as fact.
2. User confirmation that "Falcon" means JLPL Falcon View.
3. TMA to reconcile the Marbella pin with the OSM address reference (see `INTERFACE_RECONCILIATION.md`).

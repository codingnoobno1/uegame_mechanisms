# 11 · Corrected Sector 82A Building Spatial Eligibility & Land-Use Constraints

**Machine-Readable Registry (all `1,370` buildings):** [building_spatial_eligibility.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/building_spatial_eligibility.json)  
**Spatial Eligibility & Land-Use Map:** [05_sector82a_building_eligibility_and_context.png](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/05_sector82a_building_eligibility_and_context.png)  
**Allocation Policy:** **`pg_allocation_finalized = false`** — Earlier speculative count of `140–175` PGs is **formally retracted**. This registry provides strictly verified **geographical & exact-containment constraints**; final architectural selection (houses, limited PGs, shops, SCOs, vacant/construction plots, parks, and landmarks) will be coordinated with **Claude**.

---

## 1. Formal Retraction & Re-Audit of Earlier Approximate PG Samples

Every structural template was re-tested across all `1,370` M1 corrected polygons using **exact rotated 2D Shapely polygon containment (`covers()` within `2 cm` tolerance, zero stretching)**, site-mode compatibility (attached vs detached party-wall), and verified OSM land-use context. **4 of the 6 earlier approximate sample claims FAILED and are formally rejected:**

| Building ID | Earlier Approximate Claim | Actual Corrected MBB & Area | Party-Wall / Zone | Exact Result | Rejection / Verification Reason |
|---|---|---|---|:---:|---|
| `ovt_56ba792e-d81e-46b0-8545-638d022c38a0` | `PG_Detached_8x14` (`C01`) | `9.41 × 16.26 m` (`153.02 m²`) | Detached / `C01` | **PASS** | Exact rotated `8 × 14 m` fits strictly inside polygon (`73.2%` coverage). |
| `ovt_e5134d95-ed2f-4d92-be1d-b042550873ed` | `PG_Detached_8x14` (`C04`) | `8.88 × 12.26 m` (`108.88 m²`) | Detached / `C04` | **REJECTED** | `12.26 m < 14.0 m` — fails exact containment! Eligible only for `PG_Compact_Detached_7x12`, `Small_House_6x10`, `Shop_SCO_Compact_5x10`, `Kiosk_3x4`. |
| `ovt_afc2053e-38e8-4437-a4cf-577d72264ceb` | `PG_Attached_Row_9x16` (`C03`) | `8.56 × 14.07 m` (`120.38 m²`) | Attached / **JLPL Ind. NW** | **REJECTED** | Fails BOTH geometry (`8.56 < 9.0 m` & `14.07 < 16.0 m`) AND land use (sits inside **JLPL Industrial Area Sector 82**, OSM `way/540614417`). |
| `ovt_8519c326-f504-45de-bd85-e343774a04c9` | `PG_Wide_11x17` (`C02`) | `10.84 × 16.16 m` (`175.01 m²`) | Detached / `C02` | **REJECTED** | Fails geometry (`10.84 < 11.0 m` & `16.16 < 17.0 m`). Eligible instead for `PG_Detached_8x14` or `Kothi_Detached_10x15`. |
| `ovt_5dafc895-fcaa-42b8-bdca-a1c86f07b1c8` | `PG_Large_Hostel_14x20` (`C01`) | `12.82 × 22.11 m` (`275.38 m²`) | Detached / `C01` | **REJECTED** | Fails geometry (`12.82 < 14.0 m`). Eligible instead for `PG_Wide_11x17` or `Office_Commercial_12x18`. |
| `ovt_0adaaf47-df33-4a23-89d5-9dcb55529cdd` | `Irregular_MultiWing` (`C06`) | `15.33 × 17.54 m` (`173.96 m²`) | Attached / `C06` | **PASS** | Confirmed irregular multi-wing polygon (`wing_count ≥ 2`). |

---

## 2. Exact Sector 82A Urban Context, Land-Use Confidence & Party-Wall Distribution

Out of `1,370` corrected footprints (`935` detached, `299` attached one side, `136` attached both sides):

| Urban Context Zone | Count | Land-Use Evidence & Geographical Constraint for Developing Sector 82A |
|---|---:|---|
| `sector_82a_it_city_ne_mixed_residential` (`C01`) | `504` | Mixed developing IT City Sector 82A: houses, kothis, corner SCOs/shops, limited PGs; contains OSM `node/11892007743` (`"Near Marbella Grand"`). |
| **`jlpl_sector82_industrial_nw` (`C03`)** | **`194`** | **EXCLUDED FROM PG ELIGIBILITY:** Proven JLPL Industrial Area Sector 82 via OSM `way/540614417` (`Labat Asia Private Limited`). Route to offices/industrial/commercial! |
| `sector_82a_south_residential` (`C02`) | `192` | Mixed low-rise houses, kothis, wider detached lots (`10–12 Marla`), local corner shops, limited PGs. |
| `outer_edge_or_isolated` | `126` | Sparse developing plots, standalone houses/farm structures, road-perimeter SCO strips. |
| `amity_immediate_nw_mixed` (`C04`) | `105` | Mixed walkable residential houses, student services/shops, limited PGs immediately NW of Amity. |
| `amity_campus_exclusion` | `101` | Hand-built Amity University campus override (`r = 230 m` around origin) — suppressed from procedural builds. |
| `sector_83a_sw_developing` (`C05`) | `59` | Developing Sector 83A SW belt near Infosys Campus (`LM_INFOSYS_MOHALI_83A`). |
| `amity_immediate_east_lane` (`C06`) | `40` | Compact attached residential/shop lane directly east of Amity. |
| `active_construction_zone` | `26` | OSM `landuse=construction` — must render as active construction sites / shells, not finished PGs! |
| `park_encroachment_or_pavilion` | `22` | Inside OSM `leisure=park` — keep open green park space or small park pavilions only. |
| `osm_named_feature` (`way/540614417`) | `1` | Verified named OSM office (`Labat Asia Private Limited`). |

*(Land-use confidence ledger: `1` verified OSM named, `101` verified landmark override, `194` inferred industrial from OSM `way/540614417`, `1,010` OSM land-use polygon, `64` unclassified low confidence. Open/vacant plots outside building footprints remain strictly preserved as unbuilt developing Sector 82A land!)*

---

## 3. Exact Non-Stretched Template Eligibility Totals (`1,197` Buildable Structures)

*Note: Counts below are **non-exclusive upper-bound geometric eligibilities** (a single large detached lot may geometrically contain `Kiosk`, `Small_House`, `Kothi`, AND `PG_Detached_8x14` — Claude selects ONE final real-world use per lot so Sector 82A looks authentically mixed, with only a limited subset assigned to PGs):*

| Exact Non-Stretched Structural Template | Footprint (m) | Site Mode Gate | Exact Eligible Lots (JLPL Excluded from PG) |
|---|---|---|---:|
| `Kiosk_3x4` | `3.0 × 4.0` | Any | `1,098` |
| `Shop_SCO_Compact_5x10` | `5.0 × 10.0` | Any | `632` |
| `Small_House_6x10` | `6.0 × 10.0` | Any | `602` |
| `SCO_Standard_5.5x15` | `5.5 × 15.0` | Any | `445` |
| `PG_Compact_Detached_7x12` | `7.0 × 12.0` | Detached | `302` |
| **`PG_Detached_8x14`** *(Phase 2 Proposal A)* | **`8.0 × 14.0`** | **Detached** | **`261`** |
| `Kothi_Detached_10x15` | `10.0 × 15.0` | Detached | `233` |
| `Office_Commercial_12x18` | `12.0 × 18.0` | Any | `181` |
| **`PG_Wide_11x17`** | **`11.0 × 17.0`** | **Any** | **`178`** |
| `Attached_Row_House_7.5x14` | `7.5 × 14.0` | Attached | `136` |
| `Irregular_MultiWing_Modular` | Multi-wing union | Any (`≥ 45 m²`) | `104` |
| `PG_Narrow_Row_6x13` | `6.0 × 13.0` | Attached | `89` |
| `PG_Large_Hostel_14x20` | `14.0 × 20.0` | Any | `87` |
| **`PG_Attached_Row_9x16`** *(Phase 2 Proposal B)* | **`9.0 × 16.0`** | **Attached** | **`59`** |
| `Apartment_Block_16x24` | `16.0 × 24.0` | Any | `45` |

![Sector 82A Corrected Building Spatial Eligibility and Urban Context](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/05_sector82a_building_eligibility_and_context.png)

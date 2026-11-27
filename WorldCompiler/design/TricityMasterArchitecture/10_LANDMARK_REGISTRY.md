# 10 · Tricity Landmark & Development Registry (MCC, Falcon, Marbella Grand, Amity & Corridor)

**Machine-Readable Registry:** [landmark_coordinate_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/landmark_coordinate_registry.json)  
**Landmark Locations Map:** [02_amity_sukhna_corridor_and_landmarks.png](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/02_amity_sukhna_corridor_and_landmarks.png)  
**Mesh Generation Status:** **`meshes_generated = false`** — Pure verified coordinate & provenance registry for Claude's skyline and landmark rendering pipeline.

---

## 1. User-Requested Key Developments — Exact Audit & Honest Caveats

**Critical Finding:** None of **Amity University Punjab**, **Marbella Grand**, **Mohali Citi Centre (MCC)**, or **JLPL Falcon View** currently has a named building polygon in OpenStreetMap (`0` direct OSM name tags). Their identities, RERA/SEIAA regulatory records, coordinates, and **explicit pin uncertainties** are documented transparently below:

| Landmark | Verified Identity & Regulatory Reference | Best Verified Lat / Lon | Local ENU `(x, y, z)` m | Unreal Location `(X, Y, Z)` cm | Owning Macro-Tile | Inside `mohali_82a_amity`? | Height / Status Evidence | Confidence & Required Verification |
|---|---|---|---|---|---|---:|---|---|
| **Amity University Punjab** | Official campus origin (`Block D, Sector 82A`, `40.44 acres`, `r = 230 m` override) | `30.641744, 76.738906` | `(0.0, 0.0, 0.0)` | `(0, 0, 0)` | `MT_p000_p000` *(origin straddles 4 tiles)* | **YES** (Origin) | Multi-storey academic blocks (hand-built Unreal assets at `Z = 0`); Operational | **`HIGH_OFFICIAL_COMPLIANCE_DOCUMENT`** |
| **Marbella Grand** | SRG Group luxury high-rise, **GHS Site No. 3, Sector 82A IT City** (`11.13 acres`, `PBRERA-SAS81-PR0391`) | `30.654900, 76.732900`* *(see pin caveat!)* | `(-574.7, +1,460.1, +5.8)`* | `(-57473, -146012, 581)` | `MT_m001_p001`* *(alt OSM ref in `MT_p000_p000`)* | **AMBIGUOUS** *(see note!)* | `8–10` towers, `21–24` floors (`~70–75 m` inferred — unverified); delayed Dec 2024 target, nearing completion/partial occupancy | **`MEDIUM_NEEDS_EXACT_PARCEL_PIN_SURVEY`** — *Local OSM `node/11892007743` (`"Plot 59 Near Marbella Grand IT City 82A"`) sits at `(30.647088, 76.743985)` [ENU `(+478, +600) m`, INSIDE 82A], `1.36 km` from Mapcarta's pin! Verify exact GHS-3 parcel before placing towers.* |
| **Mohali Citi Centre (MCC)** | STJ Group multi-phase SCO retail corridor (**MCC 1–5, Walk, Avenue**), **GMADA Aerocity Blocks E & F** (200-ft Airport Rd PR-7) | `30.634256, 76.765075` | `(+2,511.2, -818.6, +3.7)` | `(251122, 81862, 372)` | `MT_p002_m001` | **NO** (`2.64 km` ESE) | G+3 / G+4 SCO showrooms (`~14–18 m` inferred); Operational + phased SEIAA EC expansion | **`MEDIUM_EC_FILING_MULTI_PHASE_COMPLEX`** — *SEIAA Punjab EC coordinate (`30°38'03.32"N, 76°45'54.27"E`). Note: generic web geocoders mistakenly map MCC to Sector 66/67 (`30.6794, 76.7288`). Digitize exact Aerocity E/F block footprints when extracting Aerocity tiles.* |
| **JLPL Falcon View ("Falcon")** | Janta Land Promoters luxury towers (**Sector 66A / JLPL Super Mega Park**, `28.5–34 acres`, `PBRERA-SAS81-PM0003/0002/0004`) | `30.660000, 76.739100` | `(+12.0, +2,024.0, +5.9)` | `(1200, -202400, 586)` | `MT_p000_p002` | **NO** (`2.02 km` N) | `10` high-rise towers, Stilt + 15 floors (`~48–52 m` inferred, Hafeez Contractor); Operational & populated | **`MEDIUM_NEEDS_USER_AND_POLYGON_CONFIRMATION`** — *Confirm with user that "Falcon" refers to JLPL Falcon View (Sector 66A) rather than another local Sector 82A Falcon plot; digitize exact tower footprints before placement.* |

---

## 2. Complete Verified Tricity Corridor & Context Landmarks (`15` Additional Anchors)

All 15 anchors below have verified OSM IDs or official EC/compliance sources (`landmark_coordinate_registry.json`):

| Landmark ID | Name & Sector | Lat / Lon | ENU `(x, y, z)` m | Dist. Amity | Owning Tile | Inside 82A / Sukhna? | OSM / Regulatory Evidence & Heights | Confidence |
|---|---|---|---:|---:|---|---:|---|---|
| `LM_JLPL_IND_82` | **JLPL Industrial Area Sec 82** (`Labat Asia`) | `30.649548, 76.733278` | `(-552.8, +856.7, +3.7)` | `1.02 km` | `MT_m001_p000` | **YES (82A)** | Local OSM `way/540614417` (`building=office`); proves Cluster `C03` is industrial | **HIGH** |
| `LM_INFOSYS_MOHALI_83A` | **Infosys Mohali** (Plots 1–3, Sec 83A) | `30.636872, 76.731542` | `(-698.6, -551.0, -0.5)` | `0.89 km` | `MT_m001_m001` | **YES (82A SW)** | Infosys EC Corner A (`30°38'12.74"N, 76°43'53.55"E`); distinct from Chd IT Park | **MED-HIGH** |
| `LM_PLAKSHA_UNIV` | **Plaksha University** (Sec 83A/101A) | `30.631651, 76.726070` | `(-1,213.0, -1,137.7, -3.5)` | `1.66 km` | `MT_m002_m002` | NO | OSM `node/12752164667` & `way/1319180691` (`50 acres`) | **HIGH** |
| `LM_IISER_MOHALI` | **IISER Mohali** (Sec 81) | `30.663127, 76.727016` | `(-1,176.0, +2,352.6, +7.6)` | `2.63 km` | `MT_m002_p002` | NO | OSM `way/760710072`; **verified levels**: Guest House `8`, Lecture Hall `2` | **HIGH** |
| `LM_ISB_MOHALI` | **ISB Mohali** (Sec 81) | `30.669872, 76.726792` | `(-1,209.0, +3,099.9, +9.1)` | `3.33 km` | `MT_m002_p003` | NO | OSM `way/620259748` | **HIGH** |
| `LM_BESTECH_SQUARE` | **Bestech Square & Business Tower** (Sec 66) | `30.675883, 76.740344` | `(+79.2, +3,786.3, +12.4)` | `3.79 km` | `MT_p000_p003` | NO | OSM `way/732508129` (**verified `building:levels = 9`**) & `way/732508664` | **HIGH** |
| `LM_CP67_MALL` | **CP67 Mall** (Sec 67) | `30.678105, 76.723102` | `(-1,576.5, +4,007.1, +14.8)` | `4.31 km` | `MT_m002_p003` | NO | OSM `way/1531386623` & `node/13147982801` | **HIGH** |
| `LM_CHD_INTL_AIRPORT` | **Chandigarh Intl. Airport Terminal** | `30.668528, 76.786522` | `(+4,516.4, +3,040.5, +13.7)` | `5.44 km` | `MT_p004_p003` | NO | OSM `way/375252499` & `relation/12223608` | **HIGH** |
| `LM_PCA_STADIUM` | **PCA IS Bindra Cricket Stadium** (Sec 64) | `30.690859, 76.737431` | `(-225.6, +5,441.9, +12.1)` | `5.45 km` | `MT_m001_p005` | NO | OSM `way/664455147` | **HIGH** |
| `LM_ELANTE_MALL` | **Nexus Elante Mall** (Chd Ind. Area I) | `30.705328, 76.801145` | `(+5,852.1, +7,142.0, +52.1)` | `9.23 km` | `MT_p005_p007` | NO | OSM `way/544678737` (key Route 1 corridor anchor) | **HIGH** |
| `LM_SECTOR_17_CHD` | **Sector 17 Plaza** (Chandigarh) | `30.740065, 76.782589` | `(+4,013.6, +10,964.1, +58.2)` | `11.68 km` | `MT_p003_p010` | NO | OSM `relation/7893056` (key Route 2 corridor anchor) | **HIGH** |
| `LM_ROCK_GARDEN` | **Rock Garden** (Sector 1, Chd) | `30.753200, 76.806630` | `(+6,292.0, +12,456.5, +71.1)` | `13.96 km` | `MT_p006_p012` | **YES (Sukhna)** | Cached `places_resolved.json`; inside snapped 5×5 Sukhna block | **HIGH** |
| `LM_SUKHNA_LAKE` | **Sukhna Lake** (Sector 1, Chd) | `30.741978, 76.817675` | `(+7,369.5, +11,230.0, +52.9)` | `13.43 km` | `MT_p007_p011` | **YES (Sukhna)** | OSM `relation/8421510` (`1.368 km²`, `Z_water = 52.91 m` local) | **HIGH** |
| `LM_PKL_SECTOR_05` | **Panchkula Sector 5** | `30.698510, 76.855330` | `(+11,054.7, +6,471.0, +42.2)` | `12.81 km` | `MT_p010_p006` | NO | Cached `places_resolved.json` | **HIGH** |
| `LM_MANSA_DEVI` | **Mata Mansa Devi Temple** (Panchkula) | `30.723800, 76.860830` | `(+11,534.8, +9,282.9, +82.2)` | `14.81 km` | `MT_p011_p009` | NO | Cached `places_resolved.json` | **HIGH** |

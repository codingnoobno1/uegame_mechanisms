# 08 · Building-to-Human Scale Ratio Mathematics

**Machine-Readable Source:** [building_dimension_registry.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_dimension_registry.csv) (columns `w_over_playerH` through `frontage_over_capsule_d`)

---

## 1. Definitions & Canonical Scale Denominators

Using the measured canonical baseline of the active playable character (`BP_ThirdPersonCharacter` / `SK_Mannequin`, Report `07`):
- Player standing mesh height: $H_p = 1.82567\text{ m}$ ($H_p^2 = 3.33307\text{ m}^2$)
- Player collision capsule diameter: $D_c = 0.70\text{ m}$ ($r_c = 0.35\text{ m}$)
- Player collision capsule projected area: $A_c = \pi r_c^2 = 0.384845\text{ m}^2$

For every building footprint (`n = 1,370`), six dimensionless scale ratios are computed:
1. $\text{Frontage} / H_p$ (`w_over_playerH`)
2. $\text{Depth} / H_p$ (`d_over_playerH`)
3. $\text{SourceHeight} / H_p$ (`h_over_playerH`) — **blank / `null` for all `1,370` buildings** because zero source heights exist (never fabricated). Separately, $\text{UEBoxHeight} / H_p$ (`ueh_over_playerH`) is reported for the `1,250` built boxes using their **seeded estimate** heights.
4. $\text{FootprintArea} / H_p^2$ (`area_over_playerH2`)
5. $\text{FootprintArea} / A_c$ (`area_over_capsule_area`)
6. $\text{Frontage} / D_c$ (`frontage_over_capsule_d`)

> [!WARNING]
> **Comparative Scale Metrics Only — NOT Occupancy Limits:** Dividing a building's footprint area by a player's capsule area (`0.3848 m²`) yields a pure dimensionless scale ratio, **never** a room count or person capacity. Actual usable interior capacity (Phase 2) must subtract external/internal masonry walls, structural columns, stairs, corridors, wet utilities, door swings, furniture footprints, third-person camera clearance (`2.08 m` boom), and safety clearances.

---

## 2. Population Ratio Distribution (`n = 1,370` Source Footprints; `n = 1,250` UE Boxes)

| Building-to-Human Ratio | Sample `n` | Min | P10 | P25 | Median (P50) | Mean | P75 | P90 | Max |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Frontage / Player Height ($W / H_p$)** | `1,370` | `1.17×` | `2.11×` | `2.93×` | **`5.00×`** | `5.98×` | `7.55×` | `10.50×` | `58.43×` |
| **Depth / Player Height ($D / H_p$)** | `1,370` | `1.24×` | `1.94×` | `2.86×` | **`5.40×`** | `6.68×` | `9.24×` | `11.96×` | `154.87×` |
| **Verified Source Height / Player Height** | **`0`** | — | — | — | — | — | — | — | — |
| **UE Generated Box Height / Player Height *(estimated)*** | `1,250` | `1.75×` | `1.75×` | `1.75×` | **`1.75×`** | `3.06×` | `3.51×` | `5.26×` | `5.26×` |
| **Footprint Area / Player Height² ($A / H_p^2$)** | `1,370` | `3.02×` | `4.79×` | `9.14×` | **`24.52×`** | `49.24×` | `61.16×` | `102.58×` | `3,191.05×` |
| **Footprint Area / Capsule Area ($A / A_c$)** | `1,370` | `26.16×` | `41.51×` | `79.16×` | **`212.40×`** | `426.44×` | `529.68×` | `888.47×` | `27,637.12×` |
| **Frontage / Capsule Diameter ($W / D_c$)** | `1,370` | `3.05×` | `5.51×` | `7.64×` | **`13.03×`** | `15.61×` | `19.70×` | `27.39×` | `152.40×` |

*(If evaluated against `SKM_Manny` `1.8054 m` or `SKM_Quinn` `1.8017 m`, all height-normalized linear ratios increase by `+1.12%` and `+1.33%` respectively; capsule-normalized ratios are identical because all three share `BP_ThirdPersonCharacter`'s `r = 0.35 m` capsule.)*

---

## 3. Spatial Interpretation of Key Scale Regimes

| Representative Building Regime | Frontage × Depth (m) | Area (m²) | $W / H_p$ | $D / H_p$ | $A / H_p^2$ | $A / A_c$ | $W / D_c$ | Architectural Scale Implication |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| **Smallest footprint (`ovt_5a648531`)** | `3.54 × 2.85` | `10.1` | `1.94×` | `1.56×` | `3.02×` | `26.2×` | `5.06×` | Single kiosk / guard cabin; barely 1.7× wider than the unobstructed third-person camera arm (`2.08 m`) |
| **P10 footprint (`~16 m²`)** | `3.86 × 3.53` | `16.0` | `2.11×` | `1.94×` | `4.79×` | `41.5×` | `5.51×` | Single-bay shop or shed; interior third-person camera boom will collide constantly unless shortened |
| **Median footprint (`~82 m²`)** | `9.12 × 9.85` | `81.7` | `5.00×` | `5.40×` | `24.52×` | `212.4×` | `13.03×` | Compact independent house scale; ~13 capsule widths across frontage before deducting walls (`0.46 m`) |
| **`PG_001` reference (`8 × 14 m`, `9.75 m` terrace)** | `8.00 × 14.00` | `112.0` | `4.38×` | `7.67×` | `33.60×` | `291.0×` | `11.43×` | At `H = 9.75 m` terrace (`5.34× H_p`), or `10.79 m` parapet (`5.91× H_p`); fits two room bays + central corridor only by narrowing rooms to `2.905 m` (`4.15× D_c`) |
| **OSM uniform row (`osm_way_540614417`)** | `9.12 × 16.02` | `145.8` | `5.00×` | `8.77×` | `43.74×` | `378.9×` | `13.03×` | Standard Mohali SCO / mid-size plot; `1.12 m` wider than `PG_001` (`+1.6 capsule diameters`) |
| **P75 urban block (`~204 m²`)** | `13.76 × 16.85` | `203.8` | `7.55×` | `9.24×` | `61.16×` | `529.7×` | `19.70×` | Comfortable double-loaded corridor or twin-unit residential/PG plan |
| **Largest footprint (`ovt_1f5b8407`)** | `64.4 × 282.7` | `10,636.0` | `35.3×` | `154.9×` | `3,191×` | `27,637×` | `92.0×` | Macro complex / merged industrial or institutional mega-block |

### Vertical Scale Note (Unreal Box Heights vs Player Height)
- Half (`626` of `1,250`) of the generated Unreal boxes stand at `3.20 m` = **`1.75× H_p`** (a single-storey box).
- `317` stand at `6.40 m` = **`3.51× H_p`** (two storeys), and `307` stand at `9.60 m` = **`5.26× H_p`** (three storeys).
- At `MaxWalkSpeed = 5.0 m/s`, the player traverses a median building frontage (`9.12 m`) in **`1.82 seconds`** and an entire `128 m` map tile in **`25.6 seconds`**.

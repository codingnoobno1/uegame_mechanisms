# 01 · Coordinate and Unit Standard

**Scope:** Verification of geographic CRS, UTM Zone 43N projection, world origin, Unreal Engine 5.3.2 axis/unit conventions, tile grid, terrain elevation datum, actor transform scaling, horizontal distance accuracy, and exact unit conversion constants.

---

## 1. Verified Coordinate Reference Chain

Source files audited: `WorldCompiler/config/tricity_regions.json`, `WorldCompiler/tricity/geo.py`, `WorldCompiler/build_ue_world.py`, and read-only Unreal dump (`raw/ue_dump.json`).

| Stage | Definition | Verified Value / Implementation |
|---|---|---|
| **Source Geographic CRS** | WGS 84 geographic degrees (`lon, lat`) | `EPSG:4326` (OSM API v0.6, Overture Maps `2026-11-18.0`, Copernicus GLO-30 DEM) |
| **Projected CRS** | WGS 84 / UTM Zone 43N | `EPSG:32643`, central meridian $\lambda_0 = 75^\circ\text{E}$, false easting $E_0 = 500{,}000\text{ m}$, scale factor $k_0 = 0.9996$ |
| **Projection Implementation** | Pure-Python Krüger / Karney series to $n^4$ (`tricity/geo.py`) | Docstring says `to n^3`, actual code implements all 4 terms (`_ALPHA`, `_BETA` through $n^4$). Uses WGS84 $a = 6{,}378{,}137.0\text{ m}$, $f = 1 / 298.257223563$. |
| **Geographic Origin** | Amity University Punjab (Block D, Sector 82A) | `lat = 30.641744°N`, `lon = 76.738906°E`, `elevation_m = 0.0` (configured flat datum) |
| **Origin UTM 43N** | `tricity.geo` vs `pyproj 3.8.0` | Easting `666,636.2576 m`, Northing `3,391,188.3045 m` — difference **0.0000 mm** (`[-0.0, -0.0] mm`) |
| **Local Metric Frame (ENU)** | Right-handed metres from shared origin | $x = E - E_0$ (East), $y = N - N_0$ (North), $z = h - h_0$ (Up); yaw CCW from $+x$ (East) |
| **Unreal World Origin** | `(0.0, 0.0, 0.0)` uu in `Tricity_Master` | Directly corresponds to Amity origin (`30.641744°N, 76.738906°E, z = 0 m`) |
| **Unreal Axis Convention** | Left-handed ESU (matches Cesium / UE default) | $X_{\text{UE}} = +100\,x$ (East), $Y_{\text{UE}} = -100\,y$ (South), $Z_{\text{UE}} = +100\,z$ (Up) |
| **Unreal Yaw Convention** | Clockwise from $+X$ seen from above ($+Z$) | $\text{Yaw}_{\text{UE}} = -\text{Yaw}_{\text{ENU}}$; Compass Bearing $= (90^\circ - \text{Yaw}_{\text{ENU}}) \bmod 360^\circ$ |
| **World-to-Meters Setting** | `WorldSettings.WorldToMeters` in `Tricity_Master` | Verified `100.0` (`1 m = 100 uu = 100 cm`) |
| **Tile Dimensions** | Regular grid anchored at `(0, 0)` | `tile_size_m = 128 m` = `12,800 uu` (matches UE5 default World Partition runtime cell size) |
| **Terrain Elevation Datum** | Active `Tricity_Master` vs available DEM | `Tricity_Master`: **flat plane at $Z = 0.0\text{ m}$** (0 Landscape actors; ground slab top at `Z = 0.0 uu`). Raw DEM: Copernicus GLO-30 DSM in **EGM2008 orthometric metres (`EPSG:3855`)**, where the Amity origin sits at `299.80 m` (range `290.94–305.73 m` across the 2 × 2 km region). |
| **Actor Transform Scaling** | `/Engine/BasicShapes/Cube.Cube` (`100 × 100 × 100 uu`, extent `±50 uu`) | `ActorScale3D = (length_m, width_m, height_m)` → world size `(100·L, 100·W, 100·H) uu` = `(L, W, H) m`. Bottom sits at $Z_{\text{loc}} - 50 \cdot S_Z = 0.0\text{ uu}$. |

---

## 2. Independent Projection & Round-Trip Verification

Cross-checked `tricity/geo.py` against `pyproj 3.8.0` (`Transformer.from_crs("EPSG:4326", "EPSG:32643", always_xy=True)`) and WGS84 ellipsoidal geodesics (`pyproj.Geod(ellps="WGS84")`):

- **Every raw Overture building vertex (`10,135` vertices across `1,786` features):**
  - Maximum horizontal discrepancy between `tricity.geo.lonlat_to_utm` and `pyproj`: **`0.000051 mm`** (51 nanometres).
  - Mean discrepancy: **`0.000049 mm`**.
- **Forward–inverse round trip (`lonlat → UTM → lonlat`):**
  - Maximum degree error across sampled region vertices and Tricity landmarks up to 14.8 km away (Sukhna Lake, Mansa Devi Temple): **`2.95 × 10⁻¹³ degrees`** (< 0.04 nm on the Earth's surface).
- **Stored compiled footprints (`buildings.json`) vs fresh re-projection of raw files:**
  - Overture (`6,291` vertices): max vertex shift `0.00699 m`, mean `0.00386 m` — strictly within the theoretical `0.01 m` coordinate-rounding bound ($\sqrt{0.005^2 + 0.005^2} = 0.00707\text{ m}$).
  - OSM (`82` vertices): max vertex shift `0.00638 m`.
  - **Reported quantization discrepancy:** `generate_buildings.py` computes `area_m2` and `centroid` from *unrounded* UTM rings, then rounds stored `footprint` vertices to `0.01 m`. Recomputing area from the stored rounded vertices introduces up to **`1.2119 m²`** drift on the largest 32-vertex footprint (`10,636.01` vs compiled `10,634.8 m²`, `0.011%`) and up to **`0.0106 m`** centroid drift (`test_03` & `test_11`, `raw/verification_report.json`).

---

## 3. Scale Distortion and Horizontal Distance Verification

At the Amity origin (`30.641744°N, 76.738906°E`, ~166.6 km east of the UTM Zone 43N central meridian `75°E`):

| Geodetic Factor | Value | Error per km |
|---|---|---|
| UTM point scale factor ($k$) at origin | `0.99994255` | **`-5.745 cm/km`** (`-57.45 ppm`) |
| Meridian convergence ($\gamma$) at origin | `+0.8865°` | Grid North lies `0.8865°` west of True North |
| Elevation factor at $h \approx 300\text{ m}$ ($R_E / (R_E + h)$) | `0.99995291` | **`-4.709 cm/km`** (`-47.09 ppm`) |
| Combined ground-to-grid factor ($k \cdot R_E / (R_E + h)$) | `0.99989547` | **`-10.453 cm/km`** (`-104.53 ppm`, ~`20.9 cm` over 2 km) |

*(Geoid undulation is not applied because no offline EGM2008 grid is bundled; its impact on the elevation factor is $< 10^{-5}$.)*

### Horizontal Distance Cross-Checks (Ellipsoidal Geodesic vs UTM Local vs Unreal World)

| Baseline Test Pair | Geodesic (m) | UTM Local (m) | Grid − Geodesic (m) | Scale Error (ppm) | Unreal Distance (uu) | Unreal (m) | Unreal − Local (m) |
|---|---:|---:|---:|---:|---:|---:|---:|
| Origin → Sector 82A OSM node | `424.0059` | `423.9818` | `-0.02410` | `-56.83` | — | — | — |
| Origin → Sector 83A OSM node | `864.0037` | `863.9529` | `-0.05086` | `-58.87` | — | — | — |
| Region West → East edge (`y = 0`) | `2000.1149` | `2000.0000` | `-0.11490` | `-57.45` | — | — | — |
| Region South → North edge (`x = 0`) | `2000.1149` | `2000.0000` | `-0.11491` | `-57.45` | — | — | — |
| Region SW corner → NE corner | `2828.5896` | `2828.4271` | `-0.16249` | `-57.45` | — | — | — |
| Building `ovt_06ef58df` → `ovt_afb8add0` | `2578.5222` | `2578.3743` | `-0.14795` | `-57.38` | `257,837.43` | `2578.3743` | **`0.00000`** |
| Building `ovt_ee5af643` → `ovt_14361791` | `489.0118` | `488.9849` | `-0.02692` | `-55.05` | `48,898.485` | `488.98485` | **`0.00000`** |

**Actor-level verification across all 1,250 built `TRC_Bldg_*` actors (`test_08` & `test_12`):**
- `1 m = 100 uu` holds identically across every actor: maximum position deviation from `compiled OBB × 100` is **`0.0000 m`** (float precision `< 0.01 uu`), maximum scale/yaw/pitch/roll deviation is **`0.0000`**, and independent reconstruction of Unreal `world_aabb` extents from `(location, yaw, scale, Cube extent ±50 uu)` matches Unreal's reported bounds to **`0.000113 uu`** (`0.0011 mm`).

---

## 4. Canonical Unit Conversion Standard

All internal storage and mathematical calculations in this audit use exact SI units (`m`, `m²`). Secondary imperial units are derived using exact international definitions (`spatial_lib.py`, verified by `test_06`):

| Quantity | Exact Conversion Constant | Inverse / Notes |
|---|---|---|
| Length (metric → UE) | `1 m = 100 cm = 100 uu` | `1 uu = 0.01 m = 1 cm` |
| Area (SI → cm²) | `1 m² = 10,000 cm² = 10,000 uu²` | Area scales as $s^2$, never $s$ |
| Area (ft² → m²) | `1 ft² = 0.09290304 m²` (`0.3048²`) | `1 m² = 10.7639104167 ft²` |
| Area (yd² → m²) | `1 yd² = 0.83612736 m²` (`0.9144²`) | `1 m² = 1.1959900463 yd²` |
| Imperial area identity | `1 yd² = 9 ft²` (exact) | Mohali plot sizes are commonly quoted in sq yd (`marla` / `kanal` / `gaj`) |
| Land area | `1 ha = 10,000 m²` · `1 km² = 1,000,000 m² = 100 ha` | `200 m² = 2,152.78 ft² = 239.20 yd²` |

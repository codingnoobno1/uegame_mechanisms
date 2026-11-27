# 02 · Global Coordinate & Vertical Datum Contract

**Source Code Authority:** [tricity/geo.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/geo.py) & [tricity/terrain_provider.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/terrain_provider.py)  
**Machine-Readable Authority:** [global_tile_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/global_tile_registry.json)

---

## 1. Canonical Horizontal Projection Standard

All Mohali, Chandigarh, and Panchkula regions MUST project through **one single immutable `WorldFrame`** — per-city or per-sector re-centering is strictly forbidden.

| Parameter | Canonical Value | Verification Source |
|---|---|---|
| **Geographic Source CRS** | `EPSG:4326` (WGS 84 Latitude / Longitude, decimal degrees) | OSM, Overture, Copernicus GeoTIFF |
| **Projected Metric CRS** | **`EPSG:32643`** — WGS 84 / UTM Zone 43N (`λ₀ = 75° E`, `k₀ = 0.9996`, `E₀ = 500,000 m`) | `config/tricity_regions.json` |
| **Projection Algorithm** | Krueger / Karney (`n⁴`) pure-Python series in `tricity/geo.py` | Verified **`0.0 mm`** discrepancy vs `pyproj` (`dem_survey_N30_E076.json`) |
| **Single Shared World Origin** | **Amity University Punjab (Block D, Sector 82A, Mohali):** `30.641744° N, 76.738906° E` | Official Amity compliance report (`30°38'30.28"N, 76°44'20.06"E`) |
| **Origin UTM 43N Coordinates** | `E₀ = 666,636.2576 m`, `N₀ = 3,391,188.3045 m` | `tricity/geo.py` & `pyproj` |
| **Local ENU Frame (Metres)** | `x = E - E₀` (East), `y = N - N₀` (North), `z = H_EGM2008 - H₀` (Up), right-handed | All offline JSON/GeoJSON compiler outputs |
| **Unreal World Frame (cm / uu)** | **`X = +100 × x` (East), `Y = -100 × y` (South), `Z = +100 × z` (Up)**, left-handed | `1 m = 100 uu` exact (`WorldFrame.local_to_unreal`) |
| **Yaw Rotation Conversion** | `Yaw_UE_deg = -Yaw_ENU_deg` (ENU CCW from East → UE CW from East because Y is negated) | `build_ue_world.py` & `setup_sukhna_lake.py` |
| **Coordinate Quantization Precision** | **`0.001 m` (1 mm)** minimum for all compiled polygons, road vertices, and boundary portals | Phase 2 M1 standard (replaces legacy `0.01 m` rounding) |

---

## 2. Canonical Vertical Datum Standard

| Parameter | Canonical Value | Notes |
|---|---|---|
| **Vertical Reference CRS** | **`EPSG:3855`** — EGM2008 Orthometric Height (metres above geoid) | Native vertical datum of `Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif` |
| **Global Origin Elevation (`H₀`)** | **`299.593 m`** EGM2008 (`ORIGIN_ELEV_EGM2008_M`) | Bilinear Copernicus sample at Amity Origin (`30.641744, 76.738906`); local `Z = 0.000 m` maps to `299.593 m` EGM2008 |
| **Amity Hand-Built Campus Compatibility** | Plateau override `r = 230 m` around `(0, 0)` flattened to `Z_local = 0.000 m` (`25 m` cosine blend) | Preserves existing hand-built Amity Horror campus assets at `Z = 0` without vertical offset |
| **UE Landscape `ZScale`** | **`200.0`** (`DEFAULT_Z_SCALE`) | Maps `uint16 [0..65535]` to **`[-512.000, +511.984] m`** local (`[-212.4, +811.6] m` EGM2008) at **`1.5625 cm`** vertical resolution |
| **Observed Tricity 20 km Relief** | **`-16.093 m` to `+319.198 m`** local (`283.50` to `618.79 m` EGM2008) | Fits comfortably inside `[-512, +512) m` with **`> 192 m` headroom** above Shivalik foothills |

---

## 3. Large World Coordinates (LWC) Precision Across Tricity

Unreal Engine `5.3.2` uses IEEE-754 **64-bit `double`** world coordinates (`FVector = UE::Math::TVector<double>`):
- Maximum distance across the planned `20.16 × 18.14 km` Tricity grid (`MT_m004_m003` to `MT_p015_p014`): `22.2 km` = `2,220,000 cm` from origin.
- `double` ULP at `2.22 × 10⁶ cm` is **`2.33 × 10⁻¹⁰ cm` (`2.33 picometres`)** — zero floating-point jitter across Mohali, Chandigarh, and Panchkula without world-origin rebasing.
- **Mesh Local Origin Rule:** Static meshes (road tiles, CDT building extrusions, water tiles) MUST store vertices relative to their local tile origin `(ox, oy)` in `float32` so single-precision GPU vertex buffers retain `< 0.01 mm` precision even at `15+ km` from `(0, 0)`.

---

## 4. Immutability Invariant (Cross-Agent Guard)

Neither the geographical compiler nor Claude's rendering/streaming layer may introduce per-region manual world offsets. Any region compiled in `WorldFrame` automatically lands at its exact metric coordinate in `Tricity_Master_WP`.

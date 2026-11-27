# 02 · Elevation Data Sources & Geodetic Reference (Phase 2)

This document specifies the geographic elevation datasets, coordinate/vertical datum standardization, bare-earth filtering strategy, and offline GIS tooling for the Tricity WorldCompiler.

---

## 1. Candidate Open Elevation Datasets

All Tricity regions (`Mohali`, `Chandigarh`, `Panchkula`, and adjoining Shivalik foothills) lie within a single **1° × 1° geographic tile: `N30 E076`** (`30.0°–31.0° N`, `76.0°–77.0° E`), with future Himalayan foothill expansion extending east into `N30 E077` (Morni Hills / Kalka / Parwanoo).

| Dataset | Acquisition Source | Resolution (at 30.6°N) | Vertical Datum | Vertical Accuracy (LE90) | Surface Type | Commercial Game Licence | Verdict |
|---|---|---|---|---|---|---|---|
| **Copernicus DEM GLO-30 (Public)** | TanDEM-X X-band radar (2011–2015), AWS Open Data COG (`s3://copernicus-dem-30m`) | 1 arcsec (~30.9 m N–S × ~26.6 m E–W) | **EGM2008 (`EPSG:3855`)** | **< 4 m abs** (global ~2.17 m on plains); **< 2 m rel** (slopes ≤ 20°) | **DSM** (includes tall buildings & dense canopy) | **Open free commercial use** with mandatory ESA/DLR/Airbus attribution | **PRIMARY RECOMMENDED SOURCE** |
| **SRTM GL1 (v3.0)** | NASA Shuttle C-band radar (Feb 2000), USGS EarthExplorer / OpenTopography | 1 arcsec (~30.9 m × ~26.6 m) | **EGM96** | ~16 m abs, ~6–10 m rel (older, noisier, void-filled) | **DSM** (partial canopy penetration in C-band) | Public domain (no licence restrictions) | **FALLBACK / CROSS-CHECK ONLY** |
| **ALOS World 3D (AW3D30 v4.1)** | JAXA PRISM optical stereo (2006–2011) | 1 arcsec (~30 m) | **EGM96** | ~5 m RMSE | **DSM** (optical cloud/shadow artifacts possible) | Free commercial with JAXA attribution | Secondary cross-check for Shivalik ridges |
| **FABDEM v1.2** | ML bare-earth derivative of Copernicus GLO-30 (University of Bristol / Fathom) | 1 arcsec (~30 m) | **EGM2008 (`EPSG:3855`)** | Inherits GLO-30 with canopy/building bias removed | **DTM (Bare-Earth)** | **CC-BY-NC-SA 4.0 (Non-Commercial!)** — commercial licence required from Fathom | **DO NOT SHIP IN COMMERCIAL BUILDS** without paid commercial licence; useful only as academic reference if licensed |
| **Survey of India / Cartosat-1 (CartoDEM)** | ISRO Bhuvan (~30 m public) | 1 arcsec (~30 m) | WGS84 ellipsoidal | ~8 m LE90 | DSM | Restrictive Bhuvan terms for commercial redistribution | Not recommended |

### Primary Selection: Copernicus DEM GLO-30 (AWS Open Data)
- **AWS S3 Public Path (No API key required, HTTPS direct GET):**
  `https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N30_00_E076_00_DEM/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`
  *(Estimated single 1°×1° COG size: ~20–35 MB; requires user approval before downloading in Milestone M0.)*
- **Mandatory In-Game Attribution (to add alongside OSM ODbL credit):**
  > *"Produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved."*
- **Why GLO-30 beats SRTM for Tricity:**
  1. Acquired 2011–2015 vs 2000 (much cleaner geometry around Chandigarh/Mohali urban expansion and Shivalik valleys).
  2. Dramatically tighter relative vertical accuracy (`< 2 m` vs `~6–10 m`), preventing false ridges on the flat Mohali plain.
  3. Native **Cloud Optimized GeoTIFF (`Float32`)** with internal tiling and DEFLATE compression—reproducible via single HTTPS fetch + SHA-256 checksum, identical to `extract_map.py`'s `.source.json` pattern.
  4. Native **EGM2008** vertical datum, avoiding EGM96→EGM2008 datum conversion offsets.

---

## 2. Coordinate Projection & Vertical Datum Contract

### 2.1 Horizontal CRS Alignment (Existing `tricity/geo.py`)
`WorldCompiler/tricity/geo.py` already implements a verified, sub-millimetre pure-Python WGS84 → **UTM Zone 43N (`EPSG:32643`)** projection using the Krüger/Karney series to $n^4$, anchored at a single Tricity origin:

| Parameter | Verified Value (`manifest.json`) |
|---|---|
| CRS | `EPSG:32643` (WGS 84 / UTM zone 43N, central meridian `75° E`) |
| Origin Label | Amity University Punjab (Sector 82A, Mohali) |
| Origin WGS84 | `30.641744° N`, `76.738906° E` |
| Origin UTM 43N | `E0 = 666,636.2576 m`, `N0 = 3,391,188.3045 m` |
| Local Frame (ENU) | `x = E - E0` (East), `y = N - N0` (North), `z = H_orthometric - origin_elev_m` (Up) |
| Unreal Frame (Left-handed cm) | `X = x × 100`, `Y = -y × 100`, `Z = z × 100` |

### 2.2 Vertical Datum Standardization
- **Canonical Vertical Datum:** **EGM2008 Orthometric Height (`EPSG:3855`)** in metres above geoid (approximating mean sea level).
- **Never Mix Datums:**
  - Copernicus GLO-30 is already in `EPSG:3855` (EGM2008).
  - If SRTM or ALOS (EGM96) is ever used as a fallback/blend source, it MUST first be converted from EGM96 to EGM2008 via `pyproj` / PROJ grid shift (`egm96_15.gtx` → `egm08_25.gtx`) before merging.
  - Note: In Northwest India (`30.6° N, 76.7° E`), the geoid undulation $N$ between the WGS84 ellipsoid and EGM2008 geoid is approximately `-35 m` to `-40 m` *(exact value to be computed programmatically during M0 via `pyproj`)*; mixing ellipsoidal and orthometric heights would introduce a catastrophic ~35–40 m cliff at data seams!

### 2.3 Region-Relative Elevation (`origin_elev_m`)
- Currently `config/tricity_regions.json` sets `"world_origin": { ..., "elevation_m": 0.0 }` as a flat-world placeholder (unchanged until M1 to preserve existing `content_sha256`).
- **Measured from Copernicus GLO-30 `N30_E076` (VERIFIED 2026-11-25, `WorldData/Raw/dem/dem_survey_N30_E076.json`):**
  - Amity origin `(30.641744° N, 76.738906° E)`: bilinear GLO-30 EGM2008 height = **`299.593 m`** (`3×3` median `299.778 m`, `5×5` 15th-percentile bare-ground estimate `298.632 m`, DSM building bias hint `3.183 m`).
  - `tricity/geo.py` vs `pyproj 3.8.0` UTM 43N cross-check: **`0.0000 mm`** discrepancy (`E0 = 666636.2576 m`, `N0 = 3391188.3045 m`).
  - `mohali_82a_amity` (`2 × 2 km`): `290.94–305.73 m` EGM2008 (`-8.66 m` to `+6.13 m` rel, **`14.79 m`** relief, `0` nodata pixels).
  - `Tricity_TerrainLab` (`252 × 252 m` at `(-250, 500) m`): `293.00–302.25 m` EGM2008 (`-6.59 m` to `+2.65 m` rel, **`9.24 m`** relief, max slope `7.25°`).
  - `chandigarh_sukhna` (`4 × 4 km`): `338.40–459.83 m` EGM2008 (`+38.81 m` to `+160.23 m` rel, **`121.43 m`** relief, Sukhna Lake centroid `352.50 m` = `+52.91 m`).
  - `tricity_metro_20km` (`[-4, +16] × [-4, +16] km`): `283.50–618.79 m` EGM2008 (`-16.09 m` to **`+319.20 m` rel**, **`335.29 m`** relief, max slope `43.42°`) — **proving `ZScale = 100.0` (`±256 m`) would clip the Shivalik foothills by `63.2 m`**, whereas **`ZScale = 200.0` (`±512 m`)** accommodates the entire Tricity metro area with `192.8 m` headroom!
- **Migration Rule:** Lock `world_origin.elevation_m = 299.593` (or conditioned bare-earth `299.5` m) permanently in M1 before compiling heightmaps so Amity sits at `Z = 0.0 m`.
- **Why Lock One Shared `origin_elev_m` for All of Tricity:**
  1. Amity University Punjab remains at `Z = 0.0 m`, preserving zero-offset compatibility with the future rescaled Amity Level Instance and existing `PlayerStart` / `Tricity_VehicleLab` workflows.
  2. Every sector (Mohali → Chandigarh → Sukhna Lake → Panchkula → Shivalik hills) inherits real relative elevation deltas (`z_local = H_EGM2008 - origin_elev_m`) with zero artificial steps between regions.
  3. All values stay tightly centred near `Z = 0` inside Unreal's 16-bit Landscape heightmap range (`[-512 m, +512 m]` at `ZScale = 200`), maximizing vertical precision.

---

## 3. Handling Missing Values & DSM Surface-Model Artifacts

Because Copernicus GLO-30 is a **Digital Surface Model (DSM)** at ~30 m horizontal spacing, raw pixel values CANNOT be imported straight into Unreal Landscape without four deterministic conditioning passes:

### 3.1 Missing / NoData Handling
- **Detection:** Inspect GeoTIFF `nodata` metadata tag (`NaN` or `-32767` / `-9999`), plus explicit range guard (`H < 150 m` or `H > 2500 m` for the Tricity/Shivalik bbox is flagged as corrupt).
- **Repair:** Deterministic inverse-distance / Laplace harmonic inpainting (`scipy.ndimage` or pure-NumPy iterative Poisson solver) across void masks, recording exact `nodata_pixel_count` and repaired bounding boxes in `terrain_manifest.json`. Compilation fails if void area exceeds `1%` of a region without an explicit override.

### 3.2 Building & Urban Canopy Surface-Model Artifacts (DSM → Bare-Earth DTM)
At 30 m pixel spacing, X-band radar reflects off building rooftops (Sector 17, high-rise Mohali societies, Amity blocks) and dense tree groves (Sukhna Wildlife Sanctuary, Chandigarh sector parks), producing **+3 m to +18 m artificial "humps"** over flat ground!
- **Deterministic Bare-Earth Suppression Pipeline (No Non-Commercial FABDEM Required):**
  1. **Vector-Guided Masking:** Rasterize compiled Overture + OSM building footprints (dilated by `15 m`, half a DEM pixel) and `forest`/`wood` polygons into an `elevated_surface_mask` at DEM resolution.
  2. **Morphological Opening / Local Lower-Envelope Filter:** Within masked urban/forest cells, apply a progressive morphological opening (white top-hat removal, structuring radius `2–4` DEM pixels = `60–120 m`) capped by the `15th–20th` percentile of unmasked neighbouring open ground/road pixels within `150 m`.
  3. **Macro-Terrain Preservation:** Outside urban/forest masks—and specifically on slopes `> 8°` (Shivalik foothills)—preserve raw GLO-30 topography so real hills and ridges are never flattened!
  4. **Verification Metric:** Compute residual elevation roughness along known flat road networks; flag any residual urban bump `> 1.5 m` per `50 m` for review.

### 3.3 Waterbody Noise & Hydrological Artifacts
- Radar specular reflection over lakes/rivers creates spiky elevation noise over water surfaces.
- Every OSM lake polygon (`Sukhna Lake`) is flattened to a verified/locked constant water surface elevation before bathymetric carving (`07_HYDROLOGY_ENGINE.md`, `08_SUKHNA_LAKE_TERRAIN.md`).
- River polylines (`osm_way_323889771`) enforce **monotonically non-increasing downstream elevation** (priority-flood / isotonic regression along the river chainage) so water never flows uphill across noisy 30 m DSM pixels!

### 3.4 Upsampling From 30 m DEM to 1 m UE Landscape Grid
- Direct nearest-neighbor or bilinear upsampling from `30 m` → `1 m` produces faceted diamond/grid artifacts when lit by low golden-hour sunlight.
- Use **Bicubic (or Lanczos-3) spline interpolation** during `EPSG:4326` → `EPSG:32643` warp at `1.0 m` output resolution, followed by a gentle Gaussian smoothing kernel (`σ = 4–6 m`) on the base DEM layer *before* sharp vector-driven road grading, building pads, and river channels are imprinted at crisp `1.0 m` resolution!

---

## 4. Python GIS Tooling Audit & Dependency Isolation Strategy

Direct audit of all three Python environments on this workstation (2026-11-25):

| Package | System Python (`3.13.1`) | `WorldCompiler/.venv` | UE 5.3 Embedded Python (`3.9.7`) | Required Role |
|---|---|---|---|---|
| `numpy` | Installed | Installed | Not installed | Heightfield arrays, filtering, 16-bit quantization |
| `Pillow` (`PIL`) | Installed | Not installed | Not installed | 16-bit PNG heightmap & 8-bit weightmap export |
| `imageio` | Installed | Not installed | Not installed | Optional 16-bit PNG/TIFF I/O |
| `shapely` | Not installed | Installed | Not installed | Polygon buffering, rasterization, river/road clipping |
| `overturemaps` / `pyarrow` | Not installed | Installed | Not installed | Existing Overture building downloader |
| **`rasterio`** | **Not installed** | **Not installed** | **Not installed** | **GeoTIFF reading, windowed COG fetch, UTM reprojection** |
| **`osgeo` (GDAL)** | **Not installed** | **Not installed** | **Not installed** | Optional CLI (`gdalwarp`, `gdal_translate`); bundled inside `rasterio` binary wheels on Windows! |
| **`pyproj`** | **Not installed** | **Not installed** | **Not installed** | Geoid/datum verification (`EPSG:4326`+`3855` → `EPSG:32643`) |
| **`scipy`** | **Not installed** | **Not installed** | **Not installed** | Bicubic interpolation, morphological opening, EDT distance fields for smooth grading |

### Recommended Isolation Architecture (Preserving Existing Zero-Dep Core)
Follow the exact precedent established for `overturemaps` in `WorldCompiler/README.md`:
1. **Install GIS dependencies ONLY into `WorldCompiler/.venv`** (after user approval in M0):
   `rasterio`, `pyproj`, `scipy`, `Pillow` (note: Windows `rasterio` wheels ship self-contained GDAL/PROJ DLLs—no system-wide GDAL installer required!).
2. **Keep `tricity/geo.py`, `tricity/road_geometry.py`, and UE Editor Python scripts 100% dependency-free**:
   - `extract_dem.py` and `TerrainCompiler` run in `WorldCompiler/.venv`, writing standardized flat binary `float32` elevation grids (`elevation_grid.f32` + JSON sidecar) and UE-ready `16-bit PNG` / `.r16` + `8-bit` weightmaps.
   - `TerrainElevationProvider` in pure Python reads `elevation_grid.f32` using Python stdlib `struct` + `array` (zero NumPy/rasterio needed!), so `compile_region.py`, `validate_world.py`, and UE's embedded Python 3.9.7 can all query exact terrain elevations without installing any packages into Unreal Engine!

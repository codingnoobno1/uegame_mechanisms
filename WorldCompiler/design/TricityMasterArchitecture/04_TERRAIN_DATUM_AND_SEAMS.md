# 04 · Terrain Elevation Datum, DSM Audit & Seam Continuity Proof

**Machine-Readable Proof:** [terrain_boundary_contract.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/terrain_boundary_contract.json)  
**Seam Validation Charts:** [03_terrain_elevation_continuity_and_seams.png](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/03_terrain_elevation_continuity_and_seams.png)  
**Source Code Audited:** [tricity/terrain_compiler.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/terrain_compiler.py) & [tricity/terrain_provider.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/terrain_provider.py)

---

## 1. Copernicus GLO-30 Audit — DSM vs. Bare-Earth Reality

**Verified Facts (from `Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif` & `dem_survey_N30_E076.json`):**
- **Product:** Copernicus GLO-30 **Digital Surface Model (DSM)** (`WorldDEM-30` radar-derived surface), `EPSG:4326` horizontal, `EPSG:3855` **EGM2008 orthometric height** vertical, `1.0 arcsec` (`~26.62 m` E–W × `30.87 m` N–S at `30.64° N`), `3,600 × 3,600` `float32`, `0` nodata pixels, SHA-256 `1f682577...9b6142`.
- **Origin Elevation:** `ORIGIN_ELEV_EGM2008_M = 299.593 m` (bilinear sample at Amity Origin `30.641744° N, 76.738906° E`; `3×3` neighbor range `[298.908, 301.815] m`; **`dsm_building_bias_hint_m = 3.183 m`**).
- **Direct Measurement of Embedded Building/Canopy Artifacts in Sector 82A (`56,167` building pixels at `2.0 m/quad`):**
  - Comparing raw reprojected GLO-30 against bare-earth filtered `suppress_dsm_surface_artifacts()` across `mohali_82a_amity` reveals measurable positive building-footprint surface bias (mean `+0.0131 m`, P90 `+0.0451 m`, max **`+0.5608 m`** residual even after 4 m smoothing, on top of `+3.18 m` local dense-cluster spikes).
- **Architectural Rule:** Copernicus GLO-30 MUST NEVER be labelled a verified bare-earth DTM. Every macro-tile MUST run deterministic bare-earth DSM suppression (`building +2 m` mask, `forest` canopy mask, `> +2.5 m` 25 m median spike filter, `sigma = 4.0 m` smoothing) inside a shared **`128 m` halo (`64` pixels)** so that surface spikes are removed identically across tile borders.

---

## 2. Three Real Seam Bugs Found in Today's `terrain_compiler.py`

Reading [terrain_compiler.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/terrain_compiler.py#L244-L360) revealed three concrete defects that would break multi-tile continuity if tiles were stitched naively:
1. **Interior-Only Building & Road Grading (`grade_building_foundations` line 268):** Buildings are skipped if `not provider.is_in_bounds(cx, cy)`. A building `2 m` inside Tile A has a `3.0–6.0 m` cosine foundation skirt that reaches across the shared edge into Tile B—Tile A grades the border while Tile B ignores it!
2. **Disjoint Landscape Actors:** Computing surface normals from one-sided interior finite differences at the edge of separate `ALandscape` actors produces lighting creases across tile seams.
3. **Unconstrained Per-Component Top-4 Weightmaps:** Adjacent `252 m` Landscape components independently pick up to `4` active layers (`LANDSCAPE_LAYERS`). If Tile A picks `{UrbanGround, DrySoil, HealthyGrass, Gravel}` while Tile B across the seam picks `{UrbanGround, DrySoil, HealthyGrass, DryGrass}`, the 4th layer drops abruptly to `0` at the shared vertex.

---

## 3. Mathematical Border Seam Proof (Executed Directly on Copernicus GeoTIFF)

We tested two independent `1,008 × 1,008 m` (`505 × 505` vert) adjacent tile pairs — **Sector 82A Urban Seam (`x = 0.0 m`: `MT_m001_p000 ↔ MT_p000_p000`)** and **Sukhna Lake / Shivalik Steep Foothills Seam (`x = 7,056.0 m`: `MT_p006_p011 ↔ MT_p007_p011`)**:

| Seam Continuity Test (`505` Shared Border Vertices) | Sector 82A Urban (`x = 0 m`) | Sukhna / Shivalik (`x = 7,056 m`) | Verdict |
|---|---:|---:|:---:|
| **1. Raw Reprojected DEM (`Resampling.cubic`) Max Diff** | `0.0305 mm` | `0.0000 mm` | **PASS** |
| **2. Bare-Earth Halo-Suppressed (`128 m` halo) Max Diff** | `0.0068 mm` | `0.4616 mm` | **PASS** |
| **3. LEGACY Interior-Only Grading (Broken Baseline)** | **`25.263 cm` CLIFF (`66` verts)** | `0.046 cm` (`45` verts) | **FAIL (PROVEN)** |
| **4. PROPOSED Shared-Halo Grading (`float32`) Max / RMS Diff** | **`0.0141 mm` / `0.0026 mm`** | **`0.4616 mm` / `0.095 mm`** | **PASS (`< 0.5 mm`)** |
| **5. PROPOSED UE Landscape `uint16` Diff (`ZScale = 200`, `1.5625 cm` step)** | **`0` steps (`0.0000 cm`)** | **`0` steps (`0.0000 cm`)** | **EXACT MATCH** |
| **6. `uint16` Quantization Half-LSB Residual vs `float32`** | `0.7804 cm` (`≤ 0.78125 cm`) | `0.7808 cm` (`≤ 0.78125 cm`) | **BOUNDED** |
| **7. Surface Normal Discontinuity: Disjoint One-Sided vs Shared-Halo** | `3.6545°` → **`0.0343°`** | `0.8395°` → **`0.0343°`** | **UNIFIED LANDSCAPE REQUIRED** |
| **8. Border Cross-Slope Curvature (P95 / Max `|Δgrade|`)** | `0.0065` / `0.0639` | `0.0112` / `0.0725` | **SMOOTH** |

---

## 4. Mandatory Global Terrain Sampling Pipeline (6-Point Seam Contract)

1. **Global Integer Lattice:** Every tile origin `(x_min, y_min)` MUST satisfy `x_min = 1008 × ix`, `y_min = 1008 × iy` (`quad_spacing = 2.0 m`, `505 × 505` verts).
2. **Identical Shared `128 m` Halo Inputs:** Reprojection (`Resampling.cubic` on `Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`), DSM suppression (`suppress_dsm_surface_artifacts`), building foundation grading (`grade_building_foundations` sorted by stable `building_id`), road corridor grading (`grade_road_corridors`), and hydrology carving (`sukhna_compiler`) MUST ALL execute on the `(505 + 128) × (505 + 128) = 633 × 633` halo-padded grid using **all halo-intersecting features** before cropping `[64 : 569, 64 : 569]`.
3. **Single Unified `ALandscape` + Aligned `ALandscapeStreamingProxy` Tiles:** Never spawn disjoint `ALandscape` actors per region; all macro-tile proxies belong to one unified World Partition `ALandscape` actor so UE computes continuous normals and collision across seams natively.
4. **Collision Heightfield Continuity:** Adjacent proxies share identical `(X, Y, Z_u16)` vertices (`col = 504` of left tile ≡ `col = 0` of right tile) at `2.0 m` spacing — zero T-junctions, zero vertical steps (`0` `u16` steps verified above).
5. **Material Weightmap Border Parity (`≤ 4` Layers/Component):** Border vertices MUST normalize weights over the intersection of active layers shared by both adjacent components (mandatory common basis: `UrbanGround`, `DrySoil`, `HealthyGrass` + local 4th layer; acceptance gate `max_border_weight_diff ≤ 1/255`).
6. **Road Gradient & Water Surface Continuity:**
   - 3D road profiles crossing a macro-tile border solve over the full halo-buffered OSM edge between global junction nodes on the shared bare-earth DEM → identical border `Z` and `dz/ds`.
   - Waterbodies spanning macro-tiles (e.g., Sukhna Lake crossing `x = 7,056 m`, `x = 8,064 m`, `y = 11,088 m`) lock to a single regional datum (`Z_water = 52.910 m` local, `0.000 m` step across tile edges).

![Terrain Elevation Continuity and Seam Proof](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/03_terrain_elevation_continuity_and_seams.png)

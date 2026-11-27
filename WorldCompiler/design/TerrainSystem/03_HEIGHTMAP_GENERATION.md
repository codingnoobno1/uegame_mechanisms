# 03 · Heightmap Generation Pipeline & Quantization Spec (Phase 2)

This document specifies the reproducible, deterministic offline pipeline that transforms raw GeoTIFF DEM tiles into UE 5.3.2-compliant 16-bit heightmaps, 8-bit material weightmaps, and a shared `float32` elevation grid for downstream compilers.

---

## 1. End-to-End Deterministic Pipeline

```mermaid
flowchart LR
    A["1. extract_dem.py\nFetch COG GeoTIFF\n-> WorldData/Raw/dem/\n+ .source.json (SHA-256)"]
    B["2. Reproject & Crop\nEPSG:4326 -> EPSG:32643\nBicubic @ 1.0 m/px\n+ 128 m Halo Margin"]
    C["3. Datum & Void Repair\nVerify EGM2008\nz = H - origin_elev_m\nInpaint NoData"]
    D["4. Bare-Earth DSM Filter\nMask Overture/OSM Bldgs\n+ Forest Canopy\nMorphological Open"]
    E["5. Hydro Conditioning\nMonotonic River Slope\nLake Surface Flattening\nChannel Bed Carve"]
    F["6. Infrastructure Grading\nRoad Corridors (excl. Bridges)\nBuilding Plinth Pads\nAmity Plateau (r=230m)"]
    G["7. Manual Overrides\nApply terrain_override_registry.json\n(Fixed Elev / Blend Polygons)"]
    H["8. Export Artifacts\n- elevation_grid.f32 (shared)\n- heightmap_u16.r16 & .png\n- weightmaps/<layer>.r8\n- terrain_manifest.json"]

    A --> B --> C --> D --> E --> F --> G --> H
```

Every intermediate layer (`Base_DEM`, `Hydro_Delta`, `Infra_Delta`, `Amity_Mask`, `Override_Delta`) is also persisted as separate delta arrays so **Unreal Landscape Edit Layers** can import them non-destructively (see `04_LANDSCAPE_ARCHITECTURE.md`).

---

## 2. Exact Coordinate & North-South Orientation Mapping

A classic silent failure when importing GIS heightmaps into Unreal Engine is **North-South vertical mirroring**. Below is the exact pixel-to-world contract for Tricity:

- **Tricity Local ENU Frame:** `+x` = East, `+y` = North.
- **Tricity Unreal Frame (`tricity/geo.py:113`):** `+X = +x × 100` (East), **`+Y = -y × 100` (South)**!
- **Unreal Landscape Heightmap Pixel Convention:**
  - Pixel column `col ∈ [0, W - 1]` maps to Unreal **`+X`** (`X_min` to `X_max`, i.e., **West → East**).
  - Pixel row `row ∈ [0, H - 1]` maps to Unreal **`+Y`** (`Y_min` to `Y_max`).
  - Because Unreal **`Y_min = -y_max × 100` is NORTH** and **`Y_max = -y_min × 100` is SOUTH**, heightmap **row `0` (top of image) MUST be North (`+y_max`)** and **row `H - 1` (bottom of image) MUST be South (`+y_min`)**!
- **Exact Grid Formula for a Landscape of `(W, H)` vertices at spacing `d = 1.0 m` (`ScaleXY = 100.0` cm):**
  - Local ENU extent: `x ∈ [x_min, x_min + (W - 1) * d]`, `y ∈ [y_min, y_min + (H - 1) * d]`.
  - Vertex `(col, row)` samples UTM 43N coordinate:
    $$E(\text{col}) = E_0 + x_{\min} + \text{col} \cdot d, \qquad N(\text{row}) = N_0 + y_{\max} - \text{row} \cdot d$$
  - Unreal Landscape Actor world origin (corner vertex `(0, 0)`):
    $$X_{\text{actor}} = x_{\min} \times 100, \qquad Y_{\text{actor}} = -y_{\max} \times 100, \qquad Z_{\text{actor}} = 0.0\text{ cm}$$
- **Verification Check (Automated in `tests/test_terrain.py`):** Embed an asymmetric synthetic test hill at known local ENU `(+50 m East, +80 m North)` (`Unreal X = +5000, Y = -8000`) and verify both the raster pixel index `(col, row)` and Unreal line-trace hit coordinates agree to `< 1 cm`.

---

## 3. 16-Bit Heightmap Quantization Math (UE 5.3.2 Exact Specification)

Unreal Engine 5.3 stores Landscape heights internally as **unsigned 16-bit integers** `h ∈ [0, 65535]`, with neutral midpoint **`32768`** corresponding to `Z_local = 0.0` relative to the Landscape actor's Z location.

### 3.1 Exact Conversion Equations
At Landscape actor transform `ScaleZ = S_z` (where UE default `S_z = 100.0`):
- Base span at `S_z = 100.0`: `512.0 m` (`[-256.000 m, +255.9921875 m]`).
- General height for uint16 value `h`:
  $$z_{\text{meters}}(h) = (h - 32768) \times \frac{S_z}{100.0} \times \frac{512.0}{65536.0} = (h - 32768) \times \frac{S_z}{12800.0}$$
- Inverse quantization (metres → `uint16`):
  $$h = \text{clamp}\left(\text{round}\left(32768 + z_{\text{meters}} \times \frac{12800.0}{S_z}\right), \; 0, \; 65535\right)$$

### 3.2 Global `ZScale` Selection Across the Whole Tricity

| Candidate `ZScale` | Total Vertical Span | Range Relative to Amity (`Z = 0`) | Vertical Quantization Step | Max Quantization Error | Regional Suitability |
|---:|---:|---|---:|---:|---|
| `50.0` | `256 m` | `-128 m` to `+128 m` | `0.391 cm` | `±0.195 cm` | Mohali + Chandigarh only; **clips Shivalik foothills (> +128 m)!** |
| `100.0` (UE Default) | `512 m` | `-256 m` to `+256 m` | `0.781 cm` | `±0.391 cm` | Mohali + Chandigarh + Sukhna + lower Panchkula; clips high Morni/Kasauli foothills (`> +256 m`) |
| **`200.0` (RECOMMENDED)** | **`1,024 m`** | **`-512 m` to `+512 m`** | **`1.5625 cm`** | **`±0.781 cm`** | **Covers entire Tricity + Sukhna + Mansa Devi + Shivalik foothills up to ~830 m ASL in ONE unified Z-scale!** |
| `400.0` | `2,048 m` | `-1,024 m` to `+1,024 m` | `3.125 cm` | `±1.563 cm` | Only needed if reaching Kasauli/Shimla peaks (>1,300 m ASL); coarser road-grade steps |

**Recommendation:** Lock **`ZScale = 200.0`** globally across all Tricity landscapes (with `ZScale = 100.0` optional ONLY if the project scope permanently caps terrain below `+250 m` above Amity). At `ZScale = 200.0`, `±0.78 cm` max quantization error is well below tire radius (`39–40 cm`) and road asphalt thickness (`3 cm` + `-4 cm` subgrade depression), while future-proofing mountainous Shivalik terrain without ever re-authoring earlier sectors!

---

## 4. 16-Bit PNG vs 16-Bit RAW (`.r16`) Evaluation

| Criterion | 16-Bit Grayscale PNG (`.png`) | 16-Bit Raw Little-Endian (`.r16`) |
|---|---|---|
| Bit depth & precision | 16-bit unsigned (`0..65535`), lossless | 16-bit unsigned (`0..65535`), lossless |
| Byte order | Big-endian (PNG spec); handled automatically by decoders | **Little-endian (`<u2`)** on x86/Windows (UE `.r16` default) |
| Self-describing header | Yes (width, height, bit depth validated on import) | **No header** (must supply exact `W × H` on import) |
| File size (`2017 × 2017`) | ~2–4 MB compressed | Fixed `8,136,578 B` (~7.76 MB) |
| UE 5.3.2 Editor UI & `Import()` support | Native (`FLandscapeHeightmapFileFormat_Png`) | Native (`FLandscapeHeightmapFileFormat_Raw`) & direct `TArray<uint16>` memory load in C++ |
| External GIS/Visual inspection | Directly inspectable in QGIS, Pillow, image tools | Requires raw viewer |
| Risk of silent gamma/8-bit corruption | Moderate if opened/re-saved in consumer image editors | Zero (raw binary buffer) |

**Decision (Emit Both Deterministically):**
1. **Primary UE C++ Import & Compiler Artifact:** **`.r16` (16-bit unsigned little-endian raw)** + sidecar `terrain_manifest.json` storing exact `width`, `height`, `z_scale`, `min_elev_m`, `max_elev_m`, and `sha256`. Zero PNG decode overhead and direct zero-copy read into `TArray<uint16>` for `ALandscapeProxy::Import()`.
2. **Human Inspection & Manual UI Import Copy:** **16-bit Grayscale PNG (`I;16`)** written alongside `.r16` for visual QA, QGIS overlay, and manual Unreal Landscape Mode import if needed.
3. **Float32 Reference Grid (`elevation_grid.f32`):** Unquantized IEEE-754 `float32` metres (local `z`) used by `TerrainElevationProvider` for exact offline road/building/hydrology math before final 16-bit quantization.

---

## 5. Valid UE 5.3.2 Landscape Resolutions & Tile Boundary Stitching

### 5.1 UE 5.3.2 Valid Resolution Formula
Unreal Engine requires:
$$\text{Vertices per Axis} = (\text{Components} \times \text{SectionsPerComponent} \times \text{SubsectionQuads}) + 1$$
where `SubsectionQuads ∈ {7, 15, 31, 63, 127, 255}` and `SectionsPerComponent ∈ {1, 2}`.

| Resolution (`W × H`) | Subsection Quads | Sections/Comp | Component Size (Quads / m @ 1 m) | Components Grid | Total Span (@ 1 m/quad) | Recommended Use in Tricity |
|---|---:|---:|---:|---|---|---|
| **`253 × 253`** | `63` | `2 × 2` | `126 m` | `2 × 2` (`4` comps) | **`252 × 252 m`** | **`Tricity_TerrainLab` (Phase 9 milestone!)** — exact same component architecture (`63×63, 2×2`) as production! |
| `255 × 255` | `127` | `1 × 1` | `127 m` | `2 × 2` (`4` comps) | `254 × 254 m` | Alternate lab size (single section per component; coarser LOD transitions) |
| `505 × 505` | `63` | `2 × 2` | `126 m` | `4 × 4` (`16` comps) | `504 × 504 m` | Single small spot / isolated benchmark |
| `1009 × 1009` | `63` | `2 × 2` | `126 m` | `8 × 8` (`64` comps) | `1,008 × 1,008 m` | 1 km sector tile |
| **`2017 × 2017`** | **`63`** | **`2 × 2`** | **`126 m`** | **`16 × 16` (`256` comps)** | **`2,016 × 2,016 m`** | **Existing `mohali_82a_amity` (~2 × 2 km: `[-1008, +1008] m`, covers 100% of `±1000 m` region + 8 m apron!)** |
| `2269 × 2269` | `63` | `2 × 2` | `126 m` | `18 × 18` (`324` comps) | `2,268 × 2,268 m` | Extended Sector 82A covering full `2048 m` tile grid + `110 m` margin |
| `4033 × 4033` | `63` | `2 × 2` | `126 m` | `32 × 32` (`1,024` comps) | `4,032 × 4,032 m` | Multi-sector block (e.g. Sukhna Lake `4.3 × 3.8 km` or 4 combined Mohali sectors) |
| `8129 × 8129` | `127` | `2 × 2` | `254 m` | `32 × 32` (`1,024` comps) | `8,128 × 8,128 m` | Large macro tile (note: `254 m` components have fewer draw calls on PC, higher per-component memory on mobile) |

### 5.2 Tile Boundary Continuity (Multi-Region Seamless Stitching)
When Tricity expands from `mohali_82a_amity` (`[-1008, +1008] m`) to adjacent regions (`Sector_83A`, `AirportRoad`, `Chandigarh`, `SukhnaLake`, `Panchkula`):
1. **Shared Edge Vertex Rule:** Adjacent landscape tiles share their exact border row/column (`vertex[W-1]` of west tile == `vertex[0]` of east tile). Because every tile is sampled from the **same global `EPSG:32643` UTM grid** (`E_0 + k · 1.0 m`) using a **128 m overlap halo** during DEM filtering and road/river conditioning, boundary vertices evaluate to bit-identical `uint16` values!
2. **Global Landscape Actor vs Adjacent Landscape Tiles:** In World Partition (`Tricity_Master`), UE 5.3 supports **one continuous `ALandscape` actor partitioned into `ALandscapeStreamingProxy` actors** up to `8129 × 8129` (or tiled `ALandscape` regions aligned on exact multiples of `2016 m` / `4032 m`, e.g., `x = k × 2016 m`, `y = m × 2016 m`, sharing the exact border vertex!).
3. **Never Trim Boundary Roads Without Halo Elevation:** Any road or river crossing a region boundary queries elevation across the `128 m` halo so longitudinal slope derivatives (`dz/ds`) match continuously across region borders with zero kinks!

---

## 6. Reproducible Extraction Command Design (For Milestone M0)

```powershell
# Run inside WorldCompiler/.venv after user approves GIS packages + GLO-30 download
.venv\Scripts\python.exe extract_dem.py --tile N30_E076 --source copernicus_glo30
.venv\Scripts\python.exe compile_terrain.py --region mohali_82a_amity --resolution 2017 --zscale 200
```

Every output records `source_dem_sha256`, `osm_sha256`, `overture_sha256`, `override_sha256`, and `heightmap_sha256` in `terrain_manifest.json` so repeated compiles produce bit-identical `.r16`, `.png`, and `.r8` files.

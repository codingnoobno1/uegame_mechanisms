# 03 · Global Geographical Macro-Tile Lattice

**Machine-Readable Registries:** [global_tile_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/global_tile_registry.json) & [region_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/region_registry.json)  
**Geographical Map:** [01_tricity_macro_tile_lattice_and_coverage.png](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/01_tricity_macro_tile_lattice_and_coverage.png)

---

## 1. Decoupling Geographical Macro-Tiles from Unreal Runtime Streaming

A core architectural principle of `Tricity_Master_WP`:
- **Geographical Macro-Tiles (`1,008 m`) and Regional Tiles (`2,016 m`)** are **offline compilation, terrain-alignment, ownership, and data-versioning units** owned by the Geographical Compiler.
- **Unreal World Partition Runtime Grid Cells, Loading Ranges, and HLOD Layers** are **runtime rendering and memory-streaming units** owned strictly by **Claude** (`OpenWorldStreaming`).
- Keeping these two grids decoupled allows Claude to tune streaming ranges per platform (Windows vs Android) without ever re-compiling terrain heightmaps or breaking geographic seam alignment.

---

## 2. Mathematical Derivation of the `252 m` → `1,008 m` → `2,016 m` Lattice

Unreal Engine `5.3.2` Landscape actors require exact integer multiples of component quads (`subsection_quads ∈ {7, 15, 31, 63, 127, 255}`, `sections_per_component ∈ {1, 2}`):

| Lattice Level | Formula | Metric Size | Landscape Specs (`2.0 m/quad`) | Role |
|---|---|---:|---|---|
| **Quad Quantum** | `d = 2.0 m` | `2.0 m` | `1 × 1` quad | Global heightfield vertex grid (`x = 2k`, `y = 2m`) |
| **Landscape Component Quantum** | `63 × 2 × 2.0 m` | **`252.0 m`** | `1 × 1` component (`126` quads, `≤ 4` weight layers) | Minimum UE Landscape component & weightmap culling unit |
| **Geographical Macro-Tile (`MT`)** | `4 × 252.0 m` | **`1,008.0 × 1,008.0 m`** | `4 × 4` components (`505 × 505` verts, `1.016 km²`) | **Primary independent compile, terrain proxy, and sync ownership tile** |
| **Regional Tile (`RT`)** | `2 × 1,008.0 m` | **`2,016.0 × 2,016.0 m`** | `8 × 8` components (`1,009 × 1,009` verts, `4.064 km²`) | Sector-scale compilation bundle (matches one ~2 km Mohali/Chandigarh sector) |
| **Fine Geometry Sub-Tile (`T`)** | `128.0 m` (legacy mesh buckets) | `128.0 m` | Road / water / vegetation HISM mesh chunking | Preserved internally for mesh batching; parented to owning `MT` for sync |

### Why `1,008 m` Macro-Tiles Beat `4,032 m` Monolithic Landscapes
1. **Granular Incremental Sync:** Updating one sector tile touches `1.02 km²` (`505 × 505` verts = `0.51 MB` `.r16`) instead of re-cooking a `16.26 km²` (`8.1 MB`) monolithic landscape.
2. **Exact Nesting:** Every `2,016 m` regional tile contains exactly `2 × 2 = 4` macro-tiles; every `4,032 m` landmark block contains exactly `4 × 4 = 16` macro-tiles — zero partial components.
3. **100% Snap Compatibility with Existing Regions:**
   - `mohali_82a_amity` (`[-1,000, +1,000] m`) expands by just **`+8 m` per edge** to **`[-1,008, +1,008] m`** (`2 × 2` macro-tiles: `MT_m001_m001`, `MT_p000_m001`, `MT_m001_p000`, `MT_p000_p000`).
   - `chandigarh_sukhna` (`[5,700..9,732] × [9,600..13,632] m`, currently off the `252 m` lattice by `96 m` E / `-24 m` N) snaps cleanly to **`[5,040..10,080] × [9,072..14,112] m`** (`5 × 5 = 25` macro-tiles, capturing Rock Garden & Sector 1 edge seamlessly) — or `X[5,796..9,828], Y[9,576..13,608]` if component-only minimal snapping were ever needed (not recommended because it breaks `1,008 m` macro-tile nesting).

---

## 3. Negative Tile Index Handling (Mathematically Proven Bijection)

Because Amity Origin `(0, 0)` sits in southern Mohali, western and southern Mohali tiles (`Sector 83A`, `Plaksha`, `Sector 67/68`, `IISER`, `CP67`) carry **negative X and/or Y coordinates**. Using integer truncation (`int(x / L)`) would map BOTH `[-1008, 0)` and `[0, +1008)` to `0` — a catastrophic double-width tile bug!

**Mandatory Formula:**
$$i_x = \left\lfloor \frac{x_{\text{ENU}}}{1008.0} \right\rfloor, \qquad i_y = \left\lfloor \frac{y_{\text{ENU}}}{1008.0} \right\rfloor$$

$$\text{Tile ID} = \texttt{MT\_}\{\texttt{p}\text{ if }i_x \ge 0\text{ else }\texttt{m}\}\{|i_x|\text{:03d}\}\texttt{\_}\{\texttt{p}\text{ if }i_y \ge 0\text{ else }\texttt{m}\}\{|i_y|\text{:03d}\}$$

| Local ENU `x` (m) | `floor(x / 1008)` | Canonical Tile Prefix | Half-Open Ownership Interval | Unreal `X` Bounds (cm) |
|---:|---:|---|---|---|
| `-1,008.001` | `-2` | `MT_m002_*` | `[-2,016, -1,008)` | `[-201,600, -100,800)` |
| `-1,008.000` | `-1` | `MT_m001_*` | `[-1,008, 0)` | `[-100,800, 0)` |
| `-0.001` | `-1` | `MT_m001_*` | `[-1,008, 0)` | `[-100,800, 0)` |
| `0.000` | `0` | `MT_p000_*` | `[0, +1,008)` | `[0, +100,800)` |
| `+1,008.000` | `+1` | `MT_p001_*` | `[+1,008, +2,016)` | `[+100,800, +201,600)` |

**Unreal Y-Axis Inversion Rule:** Because `UE_Y = -100 × y_ENU`, for tile `[y_min, y_max)`:
$$\texttt{unreal\_world\_bounds\_cm.y\_min\_cm} = -100 \times y_{\max}, \qquad \texttt{y\_max\_cm} = -100 \times y_{\min}$$

---

## 4. Full Tricity Registry Coverage (`360` Macro-Tiles = `365.78 km²`)

- **Extent:** `ix ∈ [-4 .. +15]` (`X ∈ [-4,032 .. +16,128] m` = **`20.16 km`** E–W) × `iy ∈ [-3 .. +14]` (`Y ∈ [-3,024 .. +15,120] m` = **`18.144 km`** S–N) = **`360` macro-tiles** (`90` regional tiles).
- **Per-Tile Metadata Stored in [global_tile_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/global_tile_registry.json):** `tile_id`, `ix`, `iy`, `regional_tile_id`, `owner_region`, `coverage_level`, `geographic_bounds_wgs84`, `local_enu_bounds_m`, `unreal_world_bounds_cm`, `elevation_local_range_m`, `dem_source` (`sha256`), `road_source_version`, `building_source_version`, `content_checksum`, `generation_status`, `dependencies`, `neighbor_tile_ids` (all 8 directions), `boundary_ownership_rules`, and `data_confidence`.
- **Half-Open Boundary Ownership Contract:** Every building (`centroid`), road segment (`midpoint`), and junction (`node_xy`) belongs to **exactly one** macro-tile via half-open intervals `[x_min, x_max) × [y_min, y_max)`, preventing duplicate ownership on tile boundaries while keeping crossing buildings intact (never clipped!).

![Global Macro-Tile Lattice and Coverage Map](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/01_tricity_macro_tile_lattice_and_coverage.png)

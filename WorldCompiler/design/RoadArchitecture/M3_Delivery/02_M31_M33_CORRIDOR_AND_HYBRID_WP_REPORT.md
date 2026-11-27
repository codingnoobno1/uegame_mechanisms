# Phases M3.1, M3.2 & M3.3 — Amity Sector 82A → Sukhna Lake Route, Corridor Detail Bands & Hybrid Multi-Grid WP

**Engine:** Unreal Engine **5.3.2** | **Coordinate System:** Shared `WorldFrame` (EPSG:32643 UTM 43N, Origin = Amity Sector 82A `30.641744°N, 76.738906°E`)  
**Evidence Data:**
- [m31_amity_sukhna_route_audit.json](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M3_Delivery/data/m31_amity_sukhna_route_audit.json)
- [route_m31_verified.json](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_corridor/route_m31_verified.json)
- [m32_m33_corridor_compile_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M3_Delivery/data/m32_m33_corridor_compile_summary.json)

---

## 1. Phase M3.1 — Verified Routable OSM Path (Zero Invented Geometry)

Extracted strictly from read-only raw OSM (`mohali_82a_amity/osm_merged.json`, `corridor_amity_sukhna/osm_corridor_arterials_landuse.json`, `chandigarh_sukhna/osm_merged.json`) and Copernicus GLO-30 DEM (`Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`):

- **`verified_routable = True`**, **`used_construction_fallback = False`**
- **Actual Route Length:** **`17,975.1 m` (`17.975 km`)** (`13.108 km` geodesic, `1.371×` detour ratio, `19.16 min` free-flow travel time)
- **Origin:** Amity University Punjab, Sector 82A Mohali (`30.641744°N, 76.738906°E`, snapped ENU `(-12.09, +3.41)`)
- **Destination:** Sukhna Lake Parking (`30.742500°N, 76.810500°E`, snapped ENU `(+6676.73, +11285.26)`, backed by `3` real OSM parking polygons: `osm_way_1155242709`, `1454849328`, `1284450713` + pedestrian promenade links)
- **Actual Road Sequence (`65` OSM ways, `262` nodes, `21` named legs):**
  1. Amity Sector 82A campus & residential access (`366 m`)
  2. Sector 82A `RC08` commercial avenue (`1,445 m`)
  3. **`Airport Rd` PR-7** (`2,893 m`, classified `RC03_UrbanHighwayServiceLanes` in corridor schema `v3.1.0`)
  4. Chandigarh V3 sector boundary (`3,074 m`)
  5. **`Purv Marg` V2 Ceremonial Boulevard** (`3,374 m` south leg) → **`Tribune Chowk`** rotary (`91 m`) → **`Purv Marg` V2** (`3,374 m` north leg)
  6. **`Chandi Path` V3** (`748 m`) → **`Vigyan Path` V3** (`1,182 m`) → **`Sarovar Path` V3** (`533 m`) → Sukhna Lake Parking access (`124 m`)
- **Topological Features:** `105` junctions, `10` roundabouts (chowks), `1` OSM-tagged bridge + `3` waterway crossings, `3` parallel service roads, **`23` Macro-Tile portal crossings** across **`22` distinct spine `1,008 m` tiles**, **`100.0%` GLO-30 DEM coverage (`0` nodata, `-3.04 m` to `+65.11 m` along spine, `+173.55 m` climb)**.

### Minimum Geographical Coverage Proof (Why `30` Tiles Is Insufficient)

| Corridor Band | Minimum `1,008 m` Macro-Tiles | Area (`km²`) | `252 m` Cells | `256 m` Building Cells |
|---|---:|---:|---:|---:|
| `0 m` Spine Only | `25` | `25.40` | `97` | `94` |
| `0–100 m` Detailed Road | `28` | `28.45` | `151` | `146` |
| **`0–300 m` Standard Urban** | **`36`** *(exceeds 30!)* | **`36.58`** | **`267`** | **`256`** |
| `0–1,000 m` Simplified / HLOD | `62` | `63.00` | `686` | `664` |
| `1–3 km` Terrain / Skyline Horizon | `155` | `157.49` | `2,099` | — |

The continuous `LV_Tricity_82A_Sukhna_Corridor` Landscape spans **`13 × 17 = 221` snapped `1,008 m` Macro-Tiles (`224.55 km²`, `X=[-3024, +10080]`, `Y=[-3024, +14112]`)** at `4.0 m` quad spacing (`3,277 × 4,285` vertices) to guarantee `>= 2 km` terrain/skyline horizon in every direction with zero missing terrain sections.

---

## 2. Phase M3.2 — Configurable Corridor Detail Bands

Implemented via CLI parameters in [`compile_corridor_82a_sukhna_v3.py`](file:///d:/uegame/amityhorror/WorldCompiler/compile_corridor_82a_sukhna_v3.py) (`--band-detailed-m`, `--band-urban-m`, `--band-hlod-m`, `--band-horizon-m`) plus `+80 m` automatic radius boost at all 10 roundabouts, Amity Campus, and Sukhna Lake:

- **Band 0 (`0–100 m`):** `881` classified V3 roads (`1,495` active edges, `165` bridge spans, raised medians on `RC01–RC08`), `565` `252 m` visual chunks, `548` `252 m` collision chunks, **`61,468` deterministic `RefKitSpec` HISM roadside props** + `8,341` wear/dust/drain decals across `235` `FoliageGrid` chunks.
- **Band 1 (`100–300 m`):** `637` real verified buildings (Mohali 82A M1 + Chandigarh/Sukhna OSM, **`0` relocated**) + `1,310` deterministic Chandigarh sector landuse-driven buildings strictly cleared `>= 4 m` from all roads (explicitly tagged `"source": "procedural_landuse_corridor_band"`).
- **Band 2 (`300–1,000 m`):** Arterial context roads + `882` real verified buildings + `633` simplified mid-distance massing proxies grouped into `431` `256 m` `BuildingMainGrid` chunks (`3,462` total buildings, zero empty terrain next to the corridor).
- **Band 3 (`1–3 km`):** Continuous `224.55 km²` real Copernicus GLO-30 DEM graded Landscape (`-13.45 m` to `+161.10 m` capturing real Shivalik foothills) + `6` Sukhna Lake water polygons.
- *Honest QA Note on `4.0 m` Corridor Terrain Clearance:* Out of `459,666` compiled corridor asphalt vertices, `459,627` (`99.992%`) sit cleanly above quantized terrain; `39` vertices (`0.008%`) at one steep culvert transition (`C252_p0005_p0013`) show negative local clearance (`min -0.688 m`) because `apply_bilinear_asphalt_ceiling_v3` intentionally skips clamping inside `bridge_mask` spans. Drivable collision (`CollisionGrid`) sits strictly above terrain with `0` fall-throughs.

---

## 3. Phase M3.3 — Hybrid Multi-Grid World Partition Architecture

Preserves the `1,008 m` Macro-Tile lock and coordinates `BuildingMainGrid (256 m)` with Claude while applying the benchmark-proven M3.0 Fix 1 (`Grids=(...)` bare syntax) & Fix 2 (`LandscapeGridSize=2`, `504 m` proxies):

| Runtime Grid | Cell Size | Loading Range | Priority | `bBlockOnSlowStreaming` | Owned Streams |
|---|---:|---:|---:|---|---|
| `TerrainRoadGrid` | `252 m` (`25,200 cm`) | `1,008 m` | `0` | `False` | Continuous Landscape (`504 m` proxies) + `565` V3 visual road chunks |
| `CollisionGrid` | `252 m` (`25,200 cm`) | `756 m` | **`1`** | **`True`** | `548` drivable road + raised median + bridge deck collision chunks |
| `FoliageGrid` | `252 m` (`25,200 cm`) | `504 m` | `0` | `False` | `235` RefKitSpec roadside HISM props (lamps, hedges, palms, signals, signs) |
| `BuildingMainGrid` | `256 m` (`25,600 cm`) | `768 m` | `0` | `False` | `431` corridor building chunks (coordinated with Claude; does NOT prohibit `128 m` building/interior cells) |

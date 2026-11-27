# 20 — 400 km² World Scaling Plan (R19)

**Visual Reference:** [`visualizations/05_cross_tile_portals_and_upgrade_units_map.png`](visualizations/05_cross_tile_portals_and_upgrade_units_map.png)

---

## 1. Honest Geographical Assessment: `365.78 km²` (`360` Tiles) vs `~400 km²`

Our audited `global_tile_registry.json` defines **`20 × 18 = 360` canonical `1,008 m` macro-tiles**:
- **Local ENU Extent:** `X ∈ [-4,032 .. +16,128] m` (`20.160 km` E–W) × `Y ∈ [-3,024 .. +15,120] m` (`18.144 km` S–N) = **`365.7830 km²`**.
- **WGS84 Extent:** `30.612112°–30.778677° N`, `76.696370°–76.909817° E`.
- **Coverage Check:** This `365.78 km²` box ALREADY encompasses **all of Chandigarh (Sectors 1–56, Sukhna Lake, Industrial Area), all of core Mohali (Sector 82A/83A, Aerocity, IT City, Phases 1–11, PCA Stadium, International Airport), and core Panchkula (Sectors 1–28, Mansa Devi, Nada Sahib)**!

### Is Expanding Beyond 360 Tiles to `~400 km²` Geographically Justified?
- **DO NOT expand blindly just to hit the number `400`.**
- **Selective Geographic Extension (`+34` tiles → `394` tiles = `400.33 km²`) IS justified ONLY for two concrete geographical features** (not as a generic rectangle pad):
  1. **Northeast Shivalik Foothills / Morni Road Approach (`+18` tiles, `ix ∈ [+16..+17]` & `iy ∈ [+10..+15]`):** Captures real scenic hillside driving beyond Nada Sahib / Mansa Devi (`RC14_FoothillForestRoad`) — *requires downloading Copernicus GLO-30 tile `N30_E077` (east of `77°E`), which is also Claude Request #1!*
  2. **South PR-7 / Airport / Zirakpur Highway Loop (`+16` tiles, `iy = -4` along `ix ∈ [-2..+13]`):** Completes the full Mohali International Airport runway perimeter & Zirakpur/NH-5 expressway interchange so high-speed highway loops don't hit an artificial southern dead end.
- **Recommendation:** Lock **`360` tiles (`365.78 km²`) as the Phase 4B production baseline** and keep the `+34` foothill/southern loop tiles as an explicit **Phase 5 Optional Geographical Expansion** cleanly supported by the exact same `MT_<p|m>###_<p|m>###` negative/positive lattice!

---

## 2. Six Strictly Separated Spatial Units (Never Conflate Them!)

| Spatial Concept | Exact Dimension / Unit | Owner | Role |
|---|---|---|---|
| **1. Geographical Macro-Tile (`MT_*`)** | `1,008.0 × 1,008.0 m` (`505×505` verts, `128 m` halo) | Antigravity Geography | Canonical DEM, terrain seam (`0` uint16 step), global coordinates, portal registry |
| **2. Road Compilation Section** | `252.0 × 252.0 m` (`4×4` per Macro-Tile = Landscape component quantum) | Antigravity Infrastructure | Merged road StaticMesh (`asphalt/kerb/pavement/marking/skirt`), Chaos TriMesh collision, per-cell HISM props |
| **3. Development Ownership Unit** | **Chainage-Based Road Upgrade Segment (`RD_OSM_<wid>_S<nnn>`, `100–250 m` between junctions)** *(NOT arbitrary `126 m` grid chops!)* | Antigravity / Shared | Daily human/agent editing, `locked_manual` protection, Q0–Q7 quality tracking |
| **4. Runtime Streaming Cell (WP)** | `CollisionGrid` (`252 m`), `TerrainGrid` (`252 m`), `MainGrid` (`128` or `256 m` to benchmark), `FoliageGrid` (`252 m`) | Shared (Antigravity + Claude) | Dynamic runtime load/unload via predictive streaming sources |
| **5. HLOD Group** | HLOD L1 (`252 m`, `RLOD2`) & HLOD L2 (`1,008 m`, `RLOD3`) | Shared | Draw-call reduction beyond `500 m` / `1.5 km` |
| **6. Cooked Update Chunk (PAK)** | `Region × ContentKind` (`PrimaryAssetLabel`, e.g., `PAK_Mohali82A_Roads`, `PAK_ChdCore_Roads`) | Shared Release Pipeline | Incremental player patches without re-shipping entire 400 km² world |

---

## 3. Evaluation: `126 m` Dev-Cell Subdivision vs Chainage-Based Road Ownership

We explicitly evaluated subdividing each `1,008 m` Macro-Tile into `8 × 8 = 64` logical **`126 m` development cells**:
- **Where `126 m` works well:** Spatial auditing, density heatmaps, and Claude building-block neighborhood grouping.
- **Why `126 m` FAILS as a road-editing ownership unit:** Arbitrary square `126 m` lines slice right through Chandigarh's diagonal NE–SW boulevards, chop roundabouts in half, break zebra crossings, and force an artist upgrading one `200 m` market block to lock 3–4 arbitrary grid squares.
- **Recommended Hybrid Verdict:**
  - **Logical Editing & Versioning Unit:** **Stable Chainage-Based Road Segments** (`RD_OSM_<wid>_S<nnn>`, bounded cleanly from junction to junction or `<= 250 m` sub-spans) + **Junction Nodes (`JNC_<id>`)**!
  - **Compiled Unreal Mesh / Streaming Output:** Automatically clipped & merged into **`252 m` `TerrainGrid` / `CollisionGrid` chunks** (matching UE Landscape components 1:1 — zero tiny per-element Actors, zero `2,025`-actor explosions!).
  - **Shared Cross-Tile Boundary Rule:** Retains Antigravity's proven **half-open midpoint ownership rule** (`floor(x/1008)`, `floor(y/1008)`) and **exact `(x, y, z, yaw)` portal contract** (`302` portals already verified in `road_boundary_connections.json`), ensuring every multi-tile highway (`Madhya Marg`, `PR-7`, `Purv Marg`) preserves one global `RD_OSM_*` identity across all `360` tiles!

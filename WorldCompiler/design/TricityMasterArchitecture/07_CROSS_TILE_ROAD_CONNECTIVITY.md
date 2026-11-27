# 07 · Cross-Tile Road Connectivity & Seamless Stitching Architecture

**Machine-Readable Graph:** [road_boundary_connections.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/road_boundary_connections.json)  
**Connectivity Portal Map:** [04_road_boundary_connections_graph.png](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/04_road_boundary_connections_graph.png)  
**Source Code Audited:** [generate_roads.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/generate_roads.py), [road_geometry.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/road_geometry.py), [roads_3d.py](file:///d:/uegame/amityhorror/WorldCompiler/tricity/roads_3d.py)

---

## 1. Audit of Real Cross-Tile Road Networks (Sector 82A & Sukhna Lake)

Running our road-boundary analyzer across the two existing compiled road datasets verifies global OSM ID uniqueness and maps every single `1,008 m` macro-tile boundary crossing:

| Metric | `mohali_82a_amity` | `chandigarh_sukhna` | Verification Result |
|---|---:|---:|:---:|
| Total OSM road/footpath ways | `401` | `799` | Global `osm_way_<id>` IDs |
| Total road segments (`osm_way_<id>:<idx>`) | `1,503` | `4,393` | Deterministic stable IDs |
| **Duplicate segment IDs under half-open midpoint ownership** | **`0`** | **`0`** | **ZERO DUPLICATES PROVEN** |
| Intersections (`degree ≥ 2` global OSM nodes) | `428` | `746` | Shared `osm_node_<id>` anchors |
| Lanes / Lane-to-lane junction connections | `674` / `1,302` | `2,676` / `5,001` | Left-hand traffic (`drive:left`) |
| Fine `128 m` tile crossings | `546` | `1,173` | Sub-tile mesh slicing |
| **Snapped `1,008 m` macro-tile boundary portals** | **`97`** | **`205`** | Exact `(x, y, z, yaw)` logged in JSON |
| Roundabout / Bridge or Layered ways | Checked in JSON | Checked in JSON | Explicit atomic/layered rules below |

---

## 2. Deterministic Ownership Rules (Zero Duplicates, Zero Gaps)

When neighboring macro-tiles (`MT_A` and `MT_B`) are compiled independently, duplicate roads or missing triangles at the seam are mathematically eliminated by five strict ownership laws:

1. **Road Segment Ownership (Half-Open Midpoint Law):**
   - Segment `osm_way_<wid>:<i>` between OSM nodes `(a, b)` with midpoint `(m_x, m_y)` belongs to **exactly one** macro-tile:
     $$\text{Owner}(s) = \texttt{MT}(\lfloor m_x / 1008 \rfloor,\; \lfloor m_y / 1008 \rfloor)$$
   - Half-open intervals `[x_min, x_max) × [y_min, y_max)` partition $\mathbb{R}^2$ cleanly: even if `m_x == 1008.000` exactly, it maps unambiguously to `ix = 1` (never `0` and never both).
2. **Junction Ownership (Global OSM Node Law):**
   - Every intersection node `osm_node_<nid>` belongs to `MT(floor(x/1008), floor(y/1008))`. Its junction patch polygon, stop lines, and lane-connector arcs are emitted solely by the owning tile.
3. **Roundabout Atomic Ownership (No Split Roundabouts):**
   - Any OSM way/relation tagged `junction=roundabout` (Chandigarh & Mohali's iconic sector chowks!) is owned **atomically** by the single macro-tile containing the roundabout ring centroid. All incoming/outgoing radial spokes terminate at the shared global OSM entry/exit node IDs on the ring.
4. **Shared Elevation & Tangent Continuity Across Tile Borders:**
   - Every macro-tile extracts OSM ways covering its core **plus `128 m` cross-tile halo**.
   - `roads_3d.py::solve_road_profiles()` solves each road edge's Catmull-Rom spline, Gaussian elevation smoothing (`sigma = 8 m`), grade clamping (`≤ 8%` arterial, `≤ 12%` local), and cubic Hermite junction-plane pinning (`blend_len = 14 m`) across the **entire OSM edge between global junction nodes** using the **identical global bare-earth DEM**.
   - Therefore, at the exact boundary crossing point `(x_b, y_b)`, Tile A and Tile B compute identical **`Z_crown`**, identical **longitudinal slope `dz/ds`**, identical **cross-slope / kerb height (`+15 cm`) / pavement height (`+12 cm`)**, and identical **shared triangle vertices**.
5. **Bridge & Underpass (`bridge=yes` or `layer != 0`) Handling:**
   - Under `roads_3d.py`, bridge spans suppress Pass 2A terrain grading (`bridge_suppress` cosine fade) and pin deck elevation over `24 m` approach ramps (`BRIDGE_APPROACH_RAMP_M = 24.0 m`, deck thickness `0.65 m`, parapet `0.90 m`). Because `24 m << 128 m` halo, bridges crossing a macro-tile border produce identical deck/abutment geometry on both sides.

---

## 3. Road Metadata, Widths & Vehicle Navigation Connectivity

- **Width & Lane Metadata:** Preserves verified OSM `width` and `lanes` tags where present and explicitly flags estimated defaults (`width_estimated = true`) in `road_boundary_connections.json` so road-width recalibration never loses provenance.
- **Kerb & Pavement Transitions:** `KERB_W = 0.25 m`, `PAVE_W = 1.80 m`, with `KERB_JUNCTION_SETBACK_M = 4.0 m` before junctions; skirts extend `-8 cm` below final quantized Landscape height (`UNDER_ASPHALT_OFFSET_M = -0.08 m`) to guarantee zero floating edges or terrain poke-through across seams.
- **Continuous Vehicle Navigation Graph:** Because lane IDs follow `<osm_way_id>:<node_a>-<node_b>:<dir><lane_idx>` and connections link by global `osm_node_id`, a vehicle or AI agent driving from `mohali_82a_amity` through `corridor_amity_to_sukhna` into `chandigarh_sukhna` traverses one unbroken `lanes_3d` directed graph with `0.000 m` junction seam error.

![Cross-Tile Road Boundary Connections Graph](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/04_road_boundary_connections_graph.png)

# 07 — Modular Road Cross-Section System (R6)

**Visual Reference:** [`visualizations/06_cross_section_engineering_diagrams.png`](visualizations/06_cross_section_engineering_diagrams.png)  
**Machine-Readable Schema:** [`road_cross_section_schema.json`](road_cross_section_schema.json)

---

## 1. Decomposed Modular Cross-Section Components

Instead of monolithic flat ribbons (`asphalt` + optional fixed `kerb/pavement`), every road cross-section is assembled from **16 independently configurable lateral sub-components** evaluated symmetrically or asymmetrically from the centerline ($u = 0$):

1. `central_median` · 2. `turning_lane_pocket` · 3. `traffic_lanes` (carriageway) · 4. `shoulders` · 5. `kerbs` (beveled mountable) · 6. `drainage_gutter` · 7. `pavements_footpath` · 8. `cycle_tracks_v8` · 9. `green_verges` · 10. `service_roads` · 11. `parking_lanes_bays` · 12. `bus_bays` · 13. `pedestrian_crossings` · 14. `boundary_walls` · 15. `green_buffers` · 16. `visual_skirt` (`NO_COLLISION` terrain blend lip).

---

## 2. Metric Cross-Section Matrix (Observed Standards vs Game-Design Estimates)

| Profile | Total ROW (m) | Carriageway (m) | Median (m) | Kerb / Shoulder | Footpath / V8 Cycle (m) | Service / Parking (m) | Provenance Label |
|---|---:|---:|---:|---|---|---|---|
| **RC01 Expressway** | `60.0` | `2 × 10.5` | `4.0` raised barrier | `2.5 m` paved shoulder | `0.0 / 0.0` | Guardrail + `15.0 m` green | IRC:86 (`3.5 m` lane) + CMP V1 (`60–100 m` ROW) |
| **RC03 Mohali PR-7** | `61.0` (`200 ft`) | `2 × 10.5` | `7.0` planted | Beveled kerb + `4.0 m` green | `2.0 / 0.0` | `2 × 7.0 m` service lanes | **Documented:** GMADA `200 ft` PR-7 standard + estimate splits |
| **RC04 Chd V2 Marg** | `54.0` | `2 × 10.5` | `4.0` planted trees | B&W `+7 cm` beveled kerb | `2.0 / 2.5` (V8) | `2 × 5.5 m` service/parking | **Documented:** CMP V2 (`45–60 m`), V8 (`2–3 m`), IRC `3.5 m` |
| **RC06 Chd V3 Path** | `32.0` | `2 × 7.0` | `1.7` curbed | B&W `+7 cm` beveled kerb | `1.8 / 2.5` (V8) | Zero frontage; `3.5 m` wall+green | **Documented:** CMP V3 (`30–45 m`), zero direct doors |
| **RC07 V4 Market** | `24.0` | `7.5` (kerbed) | `0.0` | `+7 cm` kerb w/ dropped ramps | `2.0 / 0.0` (+`3.5 m` SCO verandah) | `5.0 m` angled + `2.8 m` parallel | **Documented:** IRC `7.5 m` kerbed 2-lane + CMP V4 (`20–30 m`) |
| **RC09 V5 Loop** | `15.0` | `7.5` | `0.0` | `+7 cm` kerb | `1.65 / 0.0` | Verge `2.1 m` | **Documented:** CMP V5 (`12–18 m`) |
| **RC10 V6 Residential** | `11.0` | `6.0` (`2×3.0`) | `0.0` | Mountable paver edge | `1.5 / 0.0` | Verge `1.0 m` | **Documented:** IRC `3.0 m` local lane + HSVP `10 m` / CMP `9–12 m` |
| **RC11 Narrow Lane** | `7.5` | `4.2` | `0.0` | Flush drain edge | `0.0 / 0.0` | Verge `1.65 m` | **Game-design estimate** (resolves 82A building overlaps!) |
| **RC12 Industrial** | `18.0` | `9.0` | `0.0` | `2.0 m` gravel shoulder | `0.0 / 0.0` | `2.5 m` truck apron | **Game-design estimate** for heavy freight clearances |
| **RC13 Mohali 82A Dev** | `16.0` | `7.0` | `0.0` | `2.0 m` unpaved dusty shoulder | `0.0 / 0.0` | `2.5 m` open plot / drain | **Game-design estimate** calibrated to Sector 82A OSM/Overture |
| **RC14 Foothill Road** | `12.0` | `6.5` | `0.0` | Natural soil ditch + guardrail | `0.0 / 0.0` | Forest edge (`2.75 m`) | **Game-design estimate** for Shivalik/Morni approach |
| **RC15 Sukhna V7** | `8.0` | `4.5` (ped) | `0.0` | Low stone parapet + lawn | `4.5 / 0.0` | Zero motor lanes | **Documented:** CMP V7 (`3–6 m`) + verified Sukhna Realism |

---

## 3. Proven Chaos Vehicle Kerb & Terrain Grounding Contract

Preserved directly from `compile_sukhna_stab.py` & `compile_sector82a_v2.py` (proven `0` chassis hits, max roll `4.70°` climbing kerb at `25 km/h`):
- **Beveled Mountable Kerb:** Height $\Delta z = +0.07\text{ m}$ over width $\Delta u = 0.35\text{ m}$ ($\theta = \arctan(0.07/0.35) = \mathbf{11.31^\circ}$).
- **Outer Pavement Taper:** `1.65 m` flat walkway + `0.75 m` outer ramp down to terrain; `2.50 m` cosine longitudinal end-tapers at driveways and junctions.
- **2×2 Bilinear DEM Sub-Base Ceiling:** Terrain under asphalt is strictly clamped $\le Z_{\text{asphalt}} - 0.070\text{ m}$, guaranteeing **`0` buried asphalt vertices** while preventing `Z`-fighting.
- **Crossfall (Crown):** `2.0%` outward slope from centerline on `>=2`-lane roads (`1.5%` on narrow lanes) to feed roadside stormwater drainage visually and support realistic puddle masks along outer kerb edges (`MPC_TricityEnvironment`).

---

## 4. Mathematical Cross-Section Transition Contract

To prevent stretched lane markings, pinched kerbs, or jagged triangle slivers during transitions (`2→3` lanes, undivided→divided, turn pockets, median nose tapers, `3.2 m` bus bays, service-road slip merges, junction approaches):

1. **Cumulative Chainage Parameterization ($s$):** Every road edge is parameterized by true arc length $s \in [0, L]$ in metres. Each lateral boundary $u_k(s)$ is a continuous scalar function of $s$.
2. **$C^1$ Cubic Hermite Taper Law:** For any width delta $\Delta w$ beginning at $s_0$, the transition spans:
   $$L_{\text{taper}} = \max\!\left(20.0\text{ m},\; 0.6 \cdot v_{\text{design, m/s}} \cdot |\Delta w|\right)$$
   with smooth offset $u(s) = u_0 + \Delta w \cdot (3t^2 - 2t^3)$, $t = (s - s_0)/L_{\text{taper}} \in [0, 1]$.
3. **Zero UV Stretching Rule:**
   - Asphalt & kerb longitudinal UV is ALWAYS world-scale chainage $U = s / L_{\text{tile}}$ (e.g., `s / 8.0 m` asphalt, `s / 2.0 m` B&W kerb).
   - Lateral UV $V = u / W_{\text{tile}}$ uses true transverse distance in metres—never `[0..1]` stretched across changing lane widths!
   - Dashed lane markings (`3.0 m` dash / `4.5 m` gap) spawn as discrete geometric ribbons ONLY once a widening pocket exceeds `2.8 m` width, guaranteeing crisp, un-stretched Indian road striping across every gore and turn bay.

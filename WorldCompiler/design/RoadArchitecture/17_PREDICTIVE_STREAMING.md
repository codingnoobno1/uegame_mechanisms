# 17 — High-Speed Predictive Streaming (R16)

**Machine-Readable Policy:** [`road_streaming_policy.json`](road_streaming_policy.json)

---

## 1. Strict Streaming Priority Hierarchy (Collision Always First)

When traversing Tricity at `6 km/h` (walking) up to `180 km/h` (`50 m/s` high-speed driving on PR-7 / NH-5 / Madhya Marg), components stream in **9 strictly prioritized independent layers** aligned with Claude Phase 4A's multi-grid World Partition policy:

1. **Terrain & Road Collision (`CollisionGrid`, `252 m` cells)** — *Hard gameplay gate; vehicle MUST NEVER enter an unactivated cell.*
2. **Road Surfaces & Kerbs (`TerrainGrid`, `252 m` visual chunks)** — Continuous driving surface & markings.
3. **Junction Geometry & Signal Controllers (`252 m`)** — Seamless intersection connectivity & signal state.
4. **Lane Graph & ZoneGraph Chunks** — Lightweight topological routing for AI traffic & GPS.
5. **Nearby Building Exteriors (`MainGrid`, Claude Phase 4A)** — Visual street enclosure (`128 m` vs `256 m` to be benchmarked).
6. **Roadside Vegetation HISMs (`FoliageGrid`, `252 m`, `NO_COLLISION`)** — Broadleaf canopy & park trees.
7. **Detailed Street Furniture & Local Decals (`180 m` range)** — Benches, signs, drains, road wear decals.
8. **Traffic & Pedestrian Agents** — Promoted from abstract/HISM tiers only after collision + ZoneGraph are active.
9. **Active Building Interiors (`ATricityBuildingInterior`, Claude)** — Dynamic sub-level streaming (`45 m` load / `60 m` unload).

---

## 2. Predictive Lookahead Model & Honest Measurement Baseline

$$\text{RequiredLookahead}(v) = v \cdot T_{\text{prep, measured}} + D_{\text{safety}}(v)$$

where:
- $T_{\text{prep}} = T_{\text{disk\_IO}} + T_{\text{async\_load}} + T_{\text{AddToWorld\_reg}} + T_{\text{Chaos\_collision\_ready}} + T_{\text{runtime\_init}}$
- $D_{\text{safety}}(v) = D_{\text{brake, wet}}(v) + 40\text{ m}$ (anchored to our measured wet braking distance on `Tricity_EnvironmentLab`: `16.93 m` at `50 km/h` wet, `28.06 m` standing water, scaling as $v^2$).

### What IS Measured vs What Is NOT YET Measured (Zero Fabrication!)
- **Measured on Disk (Single-Grid `Tricity_Master`, RTX 4060 / i7-14700F / Crucial BX500 SATA SSD, `master_wp/game.log` & `baseline_metrics.csv`):**
  - `WorldPartition::Initialize`: **`586 ms`** (`GenerateStreaming`: `319 ms`, initial `57` cells / `2,714` packages).
  - Heavy per-cell `UWorld::AddToWorld` registration spikes: **`34.61 ms` min / `35.38 ms` median / `44.85 ms` max** (driven primarily by `1,400` individual spline actors + `625` unmerged road meshes!).
  - Live driving (`95 s`, `1,074 m`, up to `49 km/h`): `wp_incomplete_frames = 133` (60-cap) / `167` (uncapped), `0` WP hitches `>33 ms` after initial warmup.
  - Sukhna non-WP high-speed driving (`117.8 km/h` over `815.7 m`): `0` gameplay hitches `>33 ms`, `p99 = 16.97 ms`.
- **Explicitly Unmeasured (Must Be Profiled in Road Lab Before Locking Constants):**
  - End-to-end **multi-grid WP cold-SSD $T_{\text{prep}}$** for `252 m` merged road + Chaos collision cells + `MainGrid` + `FoliageGrid` + HLOD has **NOT** been measured yet.

---

## 3. Provisional Speed-Band Streaming Source & Route Prediction

Aligned directly with Claude Phase 4A (`EvolvableOpenWorld/14_RUNTIME_STREAMING_POLICY.md`), a lightweight C++ `UTricityPredictiveStreamingComponent` attached to the player controller drives **two World Partition Streaming Sources**:

1. **Primary Velocity-Offset Sphere:** Centered ahead of the vehicle at `offset = speed_mps × T_lookahead` (`25 m` walking → `100 m` at `40 km/h` → `260 m` at `120 km/h` → `380 m` at `180 km/h`) with radius `160–480 m`, guaranteeing **360° lateral fallback coverage** for sudden unexpected U-turns or side-street turns!
2. **Route-Aware Secondary Probe:** When `UTricityMapDataSubsystem` has an active A\* GPS route (or when driving on a divided V1/V2/PR-7 highway with limited turns), projects a narrow secondary streaming source `400–600 m` along the upcoming road graph polyline so upcoming highway junctions and interchanges pre-warm before arrival.
3. **Hard Anti-Void Collision Safety Barrier:** If `UWorldPartitionSubsystem::IsStreamingCompleted()` reports the `CollisionGrid` cell immediately ahead along the braking vector is **not `Activated`** within `D_brake + 40 m`, the controller engages a smooth progressive **speed governor / temporary soft deceleration** (never abrupt teleporting or falling through unloaded asphalt!).

# 23 — Proposed Future Road Laboratory (R24)

**Status:** **PLANNING ONLY — DO NOT EXECUTE NOW.**  
The proposed `Tricity_RoadLab` is an isolated, non-destructive verification map (modeled directly on the success of `Tricity_EnvironmentLab` and `Tricity_VehicleLab`) used to validate **every Phase 4B system before touching `Tricity_Master` or compiling the 30-tile Amity → Sukhna corridor**.

---

## 1. Isolated Laboratory Layout (~1.2 km Closed Test Loop, 2×2 `252 m` Cells)

Designed as a continuous, drivable, walkable closed test circuit integrating all 8 required showcase environments plus independently loadable Claude Phase 4A frontage buildings:

1. **200 m Chandigarh V2 Boulevard (`RC04`):** `54 m` ROW (`2×3` lanes, `4 m` planted median, B&W beveled kerbs, twin-arm lamps, `V8` cycle track, parallel service lane, `C1` taper transition into junction).
2. **One Signalized 4-Way Arterial Junction (`JF03`/`JF05`):** Live `AJunctionTrafficController`, 3-aspect dynamic `CustomPrimitiveData` heads, countdown timers, pedestrian zebra phases, and data-driven green sector board.
3. **One Parametric Chandigarh Roundabout (`JF06`):** Clockwise LHT circulation (`16 m` radius), manicured central island, tangential entry aprons, dashed give-way markings.
4. **100 m Sector 22/35-Style SCO Market Frontage (`RC07`):** Kerbed `7.5 m` carriageway, `5.0 m` angled parking bays, pedestrian sidewalk, dropped kerb ramps, connected to **independently loadable Claude Phase 4A modular SCO facades** (proving zero mesh coupling!).
5. **100 m Established Residential Street (`RC10` / `RC11`):** `6.0 m → 4.2 m` lane transition, plot boundary walls, driveways, `NO_COLLISION` shade trees.
6. **250 m Mohali PR-7 Highway Section (`RC03`):** `61 m` ROW (`200 ft`), `14 m` high-mast lighting, W-beam guardrails, `C1` service-road slip merge (`JF07`), high-speed `120+ km/h` straightaway.
7. **100 m Mohali Sector 82A Construction Transition (`RC13`):** Smooth material & shoulder transition from curbed asphalt to dusty unpaved shoulders, patched asphalt decals, barricades, and open vacant plots.
8. **100 m Park & V7/V8 Cycle-Path Connection (`RC15` / `RC16`):** Segregated greenway pedestrian/bicycle loop linking the residential block safely to the market crossing.

---

## 2. Planned Acceptance & Profiling Matrix (16 Verification Axes)

When approved for execution in a future implementation phase, `Tricity_RoadLab` will be benchmarked on RTX 4060 (`1920×1080`, `WindowsMedium` 60-cap & uncapped + `WindowsHigh` Lumen) via automated `TricityDriveTest` runs across **all 16 criteria**:

| Category | Quantitative Pass Gate |
|---|---|
| **Walking & Pedestrian Access** | Continuous walkable sidewalk/V7/crossing path; `0` stuck steps; `0` wall/building clipping |
| **Vehicle Traversal & Collision** | `20 / 50 / 80 / 120 km/h` loops; `0` chassis hits; `99%+` wheel contact; `<= 5°` roll on `+7 cm` kerb climb |
| **Road Seams & Transitions** | `0.000 m` seam across `252 m` chunk boundaries & `C1` `2→3` lane tapers; `0` buried asphalt verts |
| **Junctions & Traffic Lights** | Valid LHT clockwise rotary yield; `1` `AJunctionTrafficController` drives all signal heads + countdowns (`0` per-bulb Tick) |
| **Traffic AI & Pedestrians** | T1/T2/T3 traffic tiers obey stop-lines & promote cleanly to Chaos on player interaction; pedestrians obey walk phases |
| **Day / Night & Weather** | Seamless integration with `TricityEnvironmentSubsystem` (`ClearSummerDay`, `ActiveMonsoonRain`, `WinterFog`, `Night`); wet puddle reflections & lamp LEDs verified |
| **Materials & Repetition** | Zero obvious asphalt tiling from `25 m` oblique camera; macro noise & regional decal profiles verified |
| **Streaming & Latency** | Measure real cold-SSD multi-grid WP $T_{\text{prep}}$ to calibrate `RequiredLookahead` constants (`17_PREDICTIVE_STREAMING.md`) |
| **Frame Time, Draws, RAM/VRAM** | `60.0 FPS` locked (`p99 <= 17.5 ms`), `0` shader/gameplay hitches `>33 ms`; road draw calls `<= 250`, road GPU `<= 0.5 ms`, VRAM within `<= 4.5 GB` budget |
| **Incremental Update Proof** | Edit 1 asphalt material, 1 signal preset, and 1 chainage unit's vegetation; verify SHA-256 diff rebuilds ONLY the affected `252 m` chunk with **zero** building or neighboring-chunk churn |

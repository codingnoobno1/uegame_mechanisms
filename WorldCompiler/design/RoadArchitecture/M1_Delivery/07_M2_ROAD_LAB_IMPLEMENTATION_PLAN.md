# 07 — Milestone M2: `Tricity_RoadLab` Implementation Plan (Awaiting Approval)

**Precondition:** Explicit user approval after reviewing Milestone M1 Gate (`08_M1_COMPLETION_GATE.md`).  
**Engine Target:** **Unreal Engine 5.3.2 ONLY** (strict adherence to `D:/uegame/UNREAL_EXCLUSIVE.lock` via `WorldCompiler/ows_arch/unreal_lock.ps1`).  
**Scope Boundary:** Isolated standalone World Partition test map `/Game/Tricity_UT/Maps/Tricity_RoadLab` (`~1.5 × 1.5 km`, `6 × 6` `252 m` cells) — **DO NOT modify `Tricity_Master` or generate all 360 tiles in M2!**

---

## 1. Objectives of Milestone M2 (`Tricity_RoadLab`)

1. **Live UE 5.3.2 Import & Validation of Road Solver V3 4-Stream Outputs:**
   - Write an isolated Unreal Python importer (`WorldCompiler/ue_import_roads_v3_lab.py`) reading `roads_v3_visual/`, `roads_v3_collision/`, `navigation/`, and `roadside_anchors/` from `Compiled_v3_pilot/`.
   - Build separate StaticMesh actors per `252 m` cell for **Visual** (`TerrainGrid`) vs **Collision** (`CollisionGrid`, toggling `enable_section_collision(sm, False, 0, 0)` → `True` so UE 5.3.2 cooks Chaos `CTF_USE_COMPLEX_AS_SIMPLE` TriMeshes properly).
   - Instantiate decoupled `roadside_anchors/street_prop_anchors.json` via per-`252 m`-cell **HISM** components (reusing verified UE 5.3.2 `SukhnaLakeRealismAssets` + `STF` + `Megascans` assets; strictly excluding UE 5.4+ `Scene_RoadsideConstruction`).
2. **Real Bridge, Curb-Fillet Junction & Beveled-Kerb Chaos Vehicle Driving Proof:**
   - Drive a Chaos vehicle across:
     - `RC11` / `RC10` residential curb-fillet intersections (`0.0 mm` seams, no invisible lips).
     - `RC05` / `RC08` beveled `+7 cm / 35 cm` (`11.31°`) kerbs at `25–40 km/h` (confirming `0` chassis snags and low roll angle).
     - Real elevated waterway bridge spans & approaches (`0` bumps/launches off abutments, clean water clearance underneath, solid parapet retention).
     - Real variable-radius LHT clockwise roundabout (`RB_017` / `RB_040`, `<= 2.0%` tilt).
3. **Empirical Multi-Grid Streaming & High-Speed Lookahead Benchmark (Replaces Unbenchmarked Targets with Measured Data!):**
   - Configure UE 5.3.2 World Partition multi-grid (`TerrainGrid 252 m`, `CollisionGrid 252 m`, `FoliageGrid 252 m`, comparing `MainGrid 128 m` vs `256 m` in coordination with Claude).
   - Benchmark high-speed Chaos vehicle runs (`80`, `140`, `200`, `260 km/h`) with cold streaming caches to **empirically measure $T_{\text{prep}}$** (`T_disk + T_deser + T_chaos_cook`) and validate `UTricityPredictiveStreamingComponent` + progressive speed-governor safety barrier (`0` falls through unactivated collision cells!).
4. **Independent GPU / Draw-Call / Memory Benchmark (Safeguard #11):**
   - Measure actual UE 5.3.2 `stat unit`, `stat RHI`, `stat scenerendering`, and `memreport` against the Phase 4B targets (`<= 0.5 ms` GPU road pass, `<= 250` active road draw calls, `<= 80 MB` active road memory) and publish measured numbers before requesting M3 corridor rollout.
5. **Single-Controller Traffic Signal & ZoneGraph Prototype:**
   - Validate one `AJunctionTrafficController` driving shared signal-head meshes via `CustomPrimitiveData` (`0` per-bulb `Tick()` actors) and import `lanes_3d.json` + `junctions_v3.json` into data-only navigation / ZoneGraph without spawning `USplineComponent` actors.
6. **Claude Southern Pilot Joint Visual Verification:**
   - Hand off `road_grading_and_collision.json v1.3.0` to Claude to confirm zero asphalt conflict on `ovt_e42b9650` and the `6 / 9` cleared Southern Pilot buildings inside the isolated pilot window.

---

## 2. M2 Exit Gate Criteria (Required Before M3 30-Tile Corridor Rollout)

- [ ] `0` buried asphalt vertices and `0` Chaos tire/kerb snags verified in live UE 5.3.2 PIE drive test.
- [ ] `0` vehicle drops through unactivated `CollisionGrid` cells at `>= 200 km/h` cold streaming.
- [ ] Measured GPU/DrawCall/Memory telemetry documented (either meeting target budgets or defining exact LOD/material adjustments before scaling).
- [ ] Real bridge deck, approach ramp, parapet, and roundabout drivable in live PIE.
- [ ] Claude confirms `road_grading_and_collision.json v1.3.0` compatibility on Southern Sector 82A Pilot.
- [ ] `Tricity_Master` remains 100% untouched throughout M2.

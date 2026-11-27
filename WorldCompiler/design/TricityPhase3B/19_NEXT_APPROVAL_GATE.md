# 19 — Phase 3B Next Approval Gate & Remaining Actions

- **Current Gate Verdict:** **P0 + P1 COMPLETE & VERIFIED OFFLINE (`100%`); P2–P4 UE RUNTIME VALIDATION QUEUED ON `UNREAL_EXCLUSIVE.lock` RELEASE**
- **World Expansion Boundary Respected:** Full `365.78 km²` Tricity generation and full `17.311 km` Amity–Sukhna corridor Unreal build have **NOT** been started.

## 1. Completed Gates (Ready for Sign-Off Now)

1. **Claude Unblocked Immediately (`Compiled_v2` `v1.2.0`):** Sector 82A terrain + all `1,370` M1 building foundations, entrances, road-facing elevations, grading requirements, and `0`-step `u16` macro-tile borders published with SHA-256 verification (`68/68` unit tests, `18/18` world checks).
2. **UE 5.3.2 Asset & Material Integrity Audit:** All `458` UE 5.4 (`v1012`) incompatible assets in `Scene_RoadsideConstruction` quarantined from pipeline usage; `67` target material families triaged (`19` reuse, `17` MI variants, `25` seamless PBR, `6` signage/trim sheets).
3. **Offline PBR Pipeline (`22 / 22 PASS`):** All Batch-1 seamless textures and 2 crisp Type-C signage/architectural sheets pass automated seam, illumination, DirectX normal, and dielectric QA with honest `PROCEDURAL_PBR_SYNTHESIS_V1` + `DERIVED_ESTIMATED` provenance.
4. **Corridor & Incremental Infrastructure:** Live ODbL OSM + `100%` Copernicus DEM corridor recalculated (`17.311 km`, `14` direct / `30` buffered new macro-tiles, `9/9` landmarks); `SharedUnrealLock` and `IncrementalJobManager` tested and proven live.
5. **Non-Mutation Verified:** Zero writes to `WorldCompiler/ows_arch/`, `WorldCompiler/design/OpenWorldStreaming/`, `Content/Tricity_UT/OWS_Phase3A/`, `amityhorror.uproject`, or `13 / 13` protected Sukhna baseline files.

## 2. Immediate Next Steps Once `claude-ows` Releases `UNREAL_EXCLUSIVE.lock`

1. **Execute Phase 3B UE 5.3.2 Validation Suite (Single Atomic Command):**
   ```powershell
   Set-Location D:\uegame\amityhorror\WorldCompiler
   .\.venv\Scripts\python.exe AssetPipeline\Scripts\run_phase3b_ue_validation.py --suite all
   ```
   - Builds `9` `M_Tricity_*` masters + `22` desktop / `21` mobile instances + `/Game/Tricity_UT/Simulation/Tricity_MaterialLab` and captures `5` lighting × `5` distance A/B plates.
   - Builds `/Game/Tricity_UT/Simulation/Tricity_TwoTilePilot_82A` (`MT_m001_m001` + `MT_p000_m001`) and executes bidirectional `X = 0` seam driving + Benchmarks A–F.
2. **Optional AI Image Upgrade When `gemini-3.1-flash-image` Capacity Recovers:** Drop regenerated images into `WorldCompiler/AssetPipeline/Incoming/` and run `pbr_processor.py --watch` to upgrade Batch-1 procedural bases 1-for-1 with zero UE asset-path changes.
3. **User Decisions Required Before Corridor Unreal Generation:**
   - Confirm **Marbella Grand** exact GMADA GHS-3 parcel polygon (resolving OSM vs Mapcarta `460 m` discrepancy).
   - Confirm **JLPL Falcon View** (`Sector 66A`, `~2.0 km` N of Amity) as the intended Falcon landmark.
   - Approve transition from `Tricity_TwoTilePilot_82A` validation to the `14`-tile direct (or `30`-tile buffered) Amity–Sukhna corridor Unreal build.
   - Connect a physical Android handset (`adb devices`) when ready for true on-device mobile benchmarking.

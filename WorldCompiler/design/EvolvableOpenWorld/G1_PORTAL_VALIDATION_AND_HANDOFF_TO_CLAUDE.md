# G1 Portal Engine — Consolidated Validation Report & Technical Handoff to Claude

- **Status:** **READY FOR G1 RUNTIME APPROVAL GATE** (City-scale portal deployment paused pending explicit approval)
- **Date:** 2026-11-26
- **Engine & Platform:** Unreal Engine 5.3.2 (`D:\uegame\amityhorror`), Win64 DX12 (RTX 4060 8 GB / 16 GB RAM)
- **Ownership Transfer:** Exclusive ownership of `TricityPortal.h`, `TricityPortal.cpp`, `TricityBuildingInterior.h`, and `TricityBuildingInterior.cpp` is hereby transferred to **Claude**. Antigravity has made **zero edits** to these files since Revision B consolidation and will not modify them further.
- **Production Safety:** `Content/Tricity_UT/MasterWorld/Tricity_Master.umap` and the normal in-place PG interior streaming system were **NOT modified**. All validation ran in the isolated World Partition lab `LV_ExpandedInterior_G1_WP` + remote sublevel `L_INT_EXP_PG_001` (`+2000 m East`, 30,000 m² 3-floor interior = `187.5×` exterior footprint).

---

## 1. Phase 1 — Consolidated Evidence Matrix by Exact Compiled Revision

To maintain strict scientific provenance, **no measurements from different compiled revisions are combined**. Every run below is bound to its exact compiled binary and source SHA-256.

| Revision Tag | Git Checkpoint Commit (`20261126_G1_Portal_Checkpoint`) | Compiled Binary & SHA-256 | Source Provenance | Evidence Runs & Key Preserved Metrics |
| --- | --- | --- | --- | --- |
| **Baseline** (`g1-baseline-pre-v41`) | `b3ec634` | Pre-V4.1 Editor DLL | `Saved/TricityBackups/2026-11-26_portal_conflict/original_pre_v41/` | Claude `V4_G1/run_134413` (initial pale-grey window baseline prior to global clip-plane / shell-exclusion fix). |
| **Claude V4.1** (`g1-claude-v41`) | `10d3c02` | V4.1 Editor DLL | `Saved/TricityBackups/2026-11-26_portal_conflict/claude_v41_reconstructed/` | Claude `V4_G1/run_v41_140506` (shell-exclusion + near-plane workaround + `-TricityPortalDiag=` RT dumps). |
| **Revision A** (`g1-hardened-revA`) | `1f7b3c8` | Pre-merge Editor DLL (14:18) | `Saved/TricityBackups/2026-11-26_portal_conflict/other_agent_1409/` + `DefaultEngine.ini` (`3CEF9A8F`) | Antigravity `V4_G1_Hardened/editor_run`: **26,130** registry lookups (**0** world-iterator fallbacks), **46.0 cm** crouched vertical parallax drop, live Chaos `SportsCar_Pawn` at **21.2 km/h** with **4/4** wheel road contact over **239.5 m**. |
| **Revision B** (`g1-validated-editor-revB`) | `aa4c5c0` | `UnrealEditor-amityhorror.dll` `4E23AFFC...3266C` (14:27:04) | `merged_v42/TricityPortal.{h,cpp}` (`84D47391` / `CC348E2B`) + `TricityBuildingInterior.{h,cpp}` (`473E6F74` / `BD7D6454`) + `TricityDriveTest.{h,cpp}` (`B082CEA2` / `B07E2AC5`) + `DefaultEngine.ini` (`3CEF9A8F`) | **BOTH** Claude `V4_G1/run_v41_142803` (**0.3714** vs **0.3772** exterior RT luminance = **1.54%** match, **0.388 s** interior readiness, 2 km round-trip + unload + retention cleanup, **48,362** lookups / **0** fallbacks) **AND** Antigravity `V4_G1_Hardened/editor_full` (`views`, `visual_parallax`, `edge_cases` [12 cycles, **106,926** lookups / **0** fallbacks], `fp_angled` [FP + ±28° + HDR], `benchmark_6stage` [Stages 1–4], `benchmark_tail` [Stages 5–6 + `ProfileGPU`]). |
| **Revision C** (`g1-handoff-revC`) | `fbc9fbc` | `UnrealEditor-amityhorror.dll` `E69ACFCE...` (15:09:39) | Claude added `FTricityLogicalLocation` / `ResolveLogicalLocation` + `UTricityPortalTestSubsystem` (`31207215` / `BACC1FB3`) | Claude `V4_G1/run_persp_20261126_150503` (perspective sidecar telemetry). Packaged Rev C jobs auto-cancelled by `UnrealJobQueue` upon Revision D detection. |
| **Revision D** (`g1-handoff-revD`) | `688af1a` | **Packaged Win64 Dev** `amityhorror.exe` `4616FAF4F1B1BFEF41B2C929BFBC94676C2FBF50E9C9AD70CC90EDEBF37EE773` (266.3 MB, 15:22:36) | Claude added `dist:lat` test hook to `UTricityPortalTestSubsystem` (`218F4A51` / `09ADEE39`); `TricityBuildingInterior`, `TricityDriveTest`, `DefaultEngine.ini` unchanged from Rev B | **Standalone Packaged Executable** `V4_G1_Hardened/packaged_run`: full `edge_cases` (**12 cycles**, **87,894** lookups / **0** fallbacks / **0.364 µs** avg), **clean 6-stage benchmark** (`r.ProfileGPU.ShowUI 0`), and **continuous gameplay MP4** (`G1_Continuous_Gameplay_Packaged.mp4`). |

All prior Claude backups under `D:\uegame\amityhorror\Saved\TricityBackups\2026-11-26_*` and diagnostic runs under `D:\uegame\amityhorror_build\V4_G1\*` are preserved completely untouched.

---

## 2. G1 Runtime Verification Matrix (All 12 Authorized Tests)

| # | Requirement | Editor (Rev B) | Packaged Win64 `.exe` (Rev D) | Quantitative Proof & Evidence Path |
| :-: | --- | :---: | :---: | --- |
| **1** | Actual exterior street rendering through all 4 mapped windows (`WIN_001..WIN_004`) | **PASS** | **PASS** | All 4 windows live-render Mohali street + skyline seamlessly across mullions (`editor_full/visual_parallax/shots/...17_all_4_windows_live_street.png`, `packaged_run/benchmark_6stage/shots/Bench_05_Interior_4_Windows_30Hz_bench_05_4_windows_30hz.png`). |
| **2** | Perspective & parallax (lateral strafe, crouch, close-up, first-person, ±28° angled) | **PASS** | **PASS** | Horizontal strafe (`Y ∈ [-362, +268] cm`), close approach (`X` to `-54.9 cm`), exact **46.00 cm** vertical crouch drop (`119.61 → 73.61 cm`), unobstructed first-person & ±28° oblique views (`editor_full/fp_angled/shots/G1_fp_and_angled_fp_01..05.png`) with zero wall clipping or aspect stretch (`vp_aspect = rt_aspect = 1.7778`). |
| **3** | Actual persistent Chaos `SportsCar_Pawn` visible through mapped windows | **PASS** | **PASS** | Live `ATricityPersistentTrafficDriver` driving real Chaos `SportsCar_Pawn` at **21.1–21.2 km/h**, **4/4 wheels** in continuous road contact; visibly crossing `WIN_001` in angled FP (`fp_04`) and spanning mullions across `WIN_002 + WIN_001` simultaneously in packaged `Bench_05`. |
| **4** | Entrance & return portal transfers (`+2000 m East` round-trip) | **PASS** | **PASS** | Exact 2 km transfer (`X=32507 → X=232060 cm` and return `X=232219 → X=32488 cm`), zero fall-through, exact original geographical position restored. |
| **5** | Destination floor trace, capsule clearance & relocation validation | **PASS** | **PASS** | Every transfer verified floor hit, sweep-free capsule clearance, and post-teleport delta check (`validated floor+capsule+reloc`); blocked destination rejected safely with zero partial transfer. |
| **6** | Authoritative interior occupancy registration | **PASS** | **PASS** | `RegisterAuthoritativeOccupant` before teleport (`AuthOcc=1`), `UnregisterAuthoritativeOccupant` on exit (`AuthOcc=0`), verified across 12 cycles + disconnect. |
| **7** | Complete interior unloading after departure | **PASS** | **PASS** | `Occupied → Retained → UnloadRequested → Unloading → Unloaded` (`loaded=false`, `unload_s = 0.096–0.201 s`; ready latency `0.199–0.200 s` in Rev B/D, `0.388 s` in Claude cold walk). |
| **8** | Exterior streaming retention & cleanup (`EndPlay` + player disconnect) | **PASS** | **PASS** | While occupied: `2` reqs (1 win) / `5` reqs (4 wins). On exit/disconnect/EndPlay: `final_ext_reqs = 0`, `disconnect_cleanups = 1`, `endplay_cleanups = 15` (Editor) / `20–22` (Packaged). |
| **9** | Repeated entry/exit stress (≥ 10 cycles) | **PASS** | **PASS** | **12 complete entry/exit round-trips** (`transfers=12`, `enable_count=12`, `disable_count=12`, zero ping-pong, zero leaked retention requests, `0` world-iterator fallbacks across `106,926` Editor / `87,894` Packaged lookups). |
| **10** | Vehicle pawn rejection at pedestrian portal | **PASS** | **PASS** | `SportsCar_Pawn` driven into `ENT_EXT` rejected **100/100** times (`vehicle_pawn_not_allowed`, `transfers=0`, `AuthOcc=0`, `packaged_run/edge_cases/shots/...edge_01_vehicle_rejected_at_portal.png`). |
| **11** | Missing destination, blocked exit & interrupted loading | **PASS** | **PASS** | Missing pair (`NONEXISTENT`): **22** clean rejections. Blocked exit: `capsule_blocked` rejected cleanly until unblocked. Interrupted load: `interrupted_count = 1` (Editor) / `2` (Packaged), clean recovery `Loading → Unloading → Unloaded → Loading → Ready` (`200.4 ms`). |
| **12** | Packaged standalone executable validation & continuous gameplay recording | **PASS** | **PASS** | Cooked Win64 Development `.exe` (`LV_ExpandedInterior_G1_WP` + `L_INT_EXP_PG_001`) passed all edge cases, clean 6-stage benchmark, and continuous gameplay recording (see Section 5 below). |

---

## 3. Six-Stage Performance Benchmark (Editor Rev B & Clean Packaged Rev D)

All captures ran at `1920×1080` main viewport (`Medium` scalability, VSync off, uncapped FPS) with mapped portal render targets at `960×540` (`0.5×` linear scale, exact `16:9` aspect `1.7778`).

### 3A. Standalone Packaged Win64 Development Benchmark (Rev D, `r.ProfileGPU.ShowUI 0` — Primary Production-Representative Dataset)

| Stage | Avg FPS | 99th-Pct Steady Low FPS* | Raw 1% Low (incl. `profilegpu`)* | GPU Avg (ms) | GPU p99 (ms) | `ProfileGPU` Capture Pass (ms) | GameThread (ms) | RenderThread (ms) | Draw Calls | Process RAM (MB) | DXGI VRAM (MB) | Captures (Δ) | RT Res | Ready / Unload Latency |
| --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | :---: | :---: |
| **1. Exterior Only (`Unloaded`)** | **252.68** | **194.30** | 37.79 | 3.271 | 4.14 | — | 1.869 | 3.499 | 234.2 | 949.6 | 844.8 | 0 | `0×0` | `200.0 / 2.4 ms` |
| **2. Interior — 0 Active Windows** | **209.32** | **131.21** | 32.56 | 4.166 | 5.07 | — | 1.999 | 3.430 | 287.2 | 996.6 | 849.2 | 0 | `0×0` | `200.3 ms` |
| **3a. Interior — 1 Window @ 30 Hz** | **171.76** | **104.95** | 26.17 | 4.594 | 6.82 | — (off-tick) | 2.679 | 5.067 | 319.0 | 1159.8 | 883.2 | 364 | `960×540` | `200.3 ms` |
| **3b. Interior — 1 Window @ 60 Hz** | **147.16** | **84.66** | 22.23 | 5.037 | 7.30 | — (off-tick) | 2.837 | 5.947 | 354.5 | 1133.0 | 883.4 | 672 | `960×540` | `200.3 ms` |
| **4a. Interior — 2 Windows @ 30 Hz** | **142.96** | **41.72** | 17.40 | 5.177 | 12.90 | — | 2.820 | 6.116 | 371.9 | 1219.6 | 971.5 | 822 | `960×540` | `200.3 ms` |
| **4b. Interior — 2 Windows @ 60 Hz** | **114.84** | **43.29** | 15.63 | 6.331 | 13.33 | `2.40 + 2.43 = 4.83 ms` (frame `11.41 ms`) | 3.033 | 7.601 | 461.8 | 1275.3 | 971.5 | 1,412 | `960×540` | `200.3 ms` |
| **5a. Interior — 4 Windows @ 30 Hz** | **89.26** | **32.26** | 9.71 | 7.007 | 14.96 | `3.50 + 2.45 + 2.33 + 3.12 = 11.40 ms` (frame `16.19 ms`) | 3.171 | 9.908 | 527.7 | 1251.3 | 974.6 | 1,404 | `960×540` | `200.3 ms` |
| **5b. Interior — 4 Windows @ 60 Hz** | **74.54** | **34.93** | 10.95 | 8.049 | 13.88 | `3.02 + 4.11 + 6.92 + 5.60 = 19.65 ms` (frame `26.43 ms`) | 3.331 | 11.773 | 667.6 | 1317.4 | 975.6 | 1,896 | `960×540` | `200.3 ms` |
| **6a. Unload Transition (no `profilegpu`)** | **263.10** | **190.00** | **180.25** | 3.358 | 4.25 | — | 1.796 | 3.594 | 229.2 | 1204.5 | 981.9 | 0 | `0×0` | `unload 197.2 ms` |
| **6. Post-Complete-Unload (`Unloaded`)** | **252.01** | **194.17** | 37.65 | 3.320 | 4.13 | — | 1.774 | 3.528 | 229.9 | 1215.6 | 981.9 | 0 | `0×0` | `unload 197.2 ms` |

*\*Note on 1% Low vs 99th-Pct Steady Low:* Running `profilegpu` mid-scenario induces one intentional ~660–700 ms synchronous RHI timestamp flush frame (`maxms = 658–704 ms`), which pulls the arithmetic top-1% mean (`Raw 1% Low`) down across every stage that invokes `profilegpu`. Compare Stage 6a (no `profilegpu`, `Raw 1% Low = 180.25 FPS`, `maxms = 7.72 ms`) and the live post-unload HUD (`189.9 FPS` 1% low) against Stage 6 (`99th-Pct Steady Low = 194.17 FPS`). Stage 1 (`252.68 FPS / 194.30 p99`) vs Stage 6 (`252.01 FPS / 194.17 p99`) proves **99.7% exact performance recovery after complete interior unloading**.

### 3B. Editor `-game` Benchmark Summary (Rev B, `editor_full/benchmark_6stage` + `benchmark_tail`)

| Stage (Editor Rev B) | Avg FPS | GPU Avg (ms) | GT (ms) | RT (ms) | RAM (MB) | VRAM (MB) | `ProfileGPU` Notes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 1. Exterior Only (`Unloaded`) | 238.36 | 2.932 | 3.011 | 2.729 | 2139.5 | 818.2 | Clean (`173` scene draws) |
| 2. Interior — 0 Windows | 158.47 | 4.118 | 4.728 | 1.334 | 2200.1 | 822.8 | `profilegpu` Slate UI opened (~2,000 extra Slate draws) |
| 3. Interior — 1 Window (30 / 60 Hz) | 155.62 / 148.85 | 4.222 / 4.349 | 4.683 / 4.710 | 1.285 / 1.272 | 2272 / 2285 | 832.6 / 832.8 | `359 / 666` captures (`960×540`), avg CPU `0.12 ms/win` |
| 4. Interior — 2 Windows (30 / 60 Hz) | 122.07 / 113.61 | 4.978 / 5.850 | 5.202 / 5.266 | 1.417 / 1.336 | 2326 / 2353 | 862.9 | `WIN_001/002`: `353/353` (30 Hz), `626/626` (60 Hz) |
| 5. Interior — 4 Windows (30 / 60 Hz) | 142.55 / 88.48 | 5.011 / 7.004 | 3.436 / 5.071 | 4.607 / 1.375 | 2301 / 2382 | 867.4 / 868.7 | Sync 4-win tick: `2.40 + 2.26 + 1.67 + 4.39 = 10.72 ms` (`16.78 ms` frame) |
| 6. Post-Complete-Unload (`Unloaded`) | 163.69* | 3.308 | 4.676 | 1.614 | 2337.2 | 850.4 | *Includes open Editor `SGPUVisualizer` Slate UI (`2,293` draws); resolved in Packaged Rev D with `r.ProfileGPU.ShowUI 0`. |

---

## 4. Technical Comparisons: Clip-Plane vs Shell-Exclusion & HDR Tonemapping

### 4A. Global Clip Plane (`r.AllowGlobalClipPlane=True`) vs Shell-Exclusion + Near-Plane Workaround

| Dimension | Global Oblique Clip Plane (`r.AllowGlobalClipPlane=True`) + `ExteriorBuildingActor` Exclusion | Shell-Exclusion + `CustomNearClippingPlane` Workaround (Claude V4.1) |
| --- | --- | --- |
| **Shader / Compile Cost** | One-time `279` shaders compiled in `9.99 s`; negligible base-pass `SV_ClipDistance0` overhead. | Zero additional shader permutations (`r.AllowGlobalClipPlane=False`). |
| **Oblique / Angled Viewing (±28°)** | **Exact geometric plane clip** parallel to the exterior facade (`ClipPlaneOffsetCm = 4.0 cm`). Zero wall bleed, zero near-plane clipping of street curbs/cars even at steep oblique angles (`fp_04`, `fp_05`). | Near plane is perpendicular to camera forward vector, NOT parallel to the wall — at steep angles it either clips foreground exterior objects near the facade or fails to clip adjacent exterior walls/porches unless manually hidden. |
| **Runtime Fragility** | Self-contained per window plane; works even when adjacent exterior buildings, trees, or props sit behind the window plane. Keeping `ExteriorBuildingActor` hidden provides defense-in-depth if `r.AllowGlobalClipPlane` is ever toggled off. | Relies on hiding the host shell actor (`HiddenActors`) + dynamic near-plane distance; does not clip non-host exterior props protruding behind the facade plane. |
| **Recommendation for Claude** | **Keep `r.AllowGlobalClipPlane=True` + `ExteriorBuildingActor` defense-in-depth** on PC/Win64. Retain Claude's automatic near-plane fallback path (`if (!bGlobalClipPlaneEnabled)`) for mobile/low-end scalability profiles where global clip planes are disabled. | Keep intact as the automatic fallback branch already present in `ATricityPortalWindow::Tick`. |

### 4B. HDR & Single-Tonemapping Pipeline Verification

- **Architecture:** `USceneCaptureComponent2D::CaptureSource = SCS_FinalColorHDR` (linear working color space, exterior daylight auto-exposed, **no** tone curve applied in capture) paired with `MaterialExpressionEyeAdaptationInverse` in `M_TricityPortal` (`ScreenPosition(ViewportUV) → PortalRT → ExposureScale → EyeAdaptationInverse → EmissiveColor`), allowing the main viewport's ACES filmic tonemapper to execute **exactly once** without dark-interior auto-exposure blowing out the sunny window.
- **RT Linear Verification (Claude `run_v41_142803`, Rev B):** Portal RT linear luminance `0.3714` vs direct exterior reference `0.3772` (**1.54% difference**).
- **First-Person Final-Viewport A/B Verification (Antigravity `editor_full/fp_angled`, Rev B):**
  - Direct Exterior Daylight Reference (`views/view_00`): `mean_lum = 0.6471`, `p95 = 0.8963`, `clipped_white = 0.008%`.
  - **`Mode 0` (`SCS_FinalColorHDR` + `EyeAdaptationInverse`, `fp_07`):** `mean_lum = 0.6257` (**3.3% match** to exterior daylight!), `p95 = 0.7701`, **`0.000%` clipped white**.
  - **`Mode 1` (`SCS_SceneColorHDR` raw, `fp_06`):** `mean_lum = 0.4262` (**34.1% under-exposed** relative to direct exterior daylight), `p95 = 0.6051`, `0.000%` clipped white.

---

## 5. Continuous Gameplay Recording (Packaged Executable — VERIFIED COMPLETE)

- **File:** `D:\uegame\amityhorror_build\V4_G1_Hardened\packaged_run\G1_Continuous_Gameplay_Packaged.mp4`
- **SHA-256:** `8110D098C2DC52E087AC649E627BB9AC44EE61E736AA02BFE1176289841861FC`
- **Format & Size:** `150.24 MB`, `840` unbroken frames (`1920×1088` H.264 `yuv420p` @ `12 FPS` = **`70.0 s`** continuous take), captured directly from the standalone packaged Win64 `amityhorror.exe` (`4616FAF4`) via lockscreen-proof fixed-timestep GPU backbuffer capture (`-UseFixedTimeStep -FPS=24`, job `g1_pkg_video_revD_v2`, `exit_code=0`).
- **Verified Unbroken Gameplay Sequence (`states_sequence = ['Ready', 'Occupied', 'Retained', 'Unloading', 'Unloaded']`):**
  1. **Small Exterior (`t = 0.0–4.4 s`, `v_0015`):** Sunny Mohali street, small white exterior building (`AuthOcc=0`, `Dist=11 m`, `Exterior Stream: RELEASED (0 reqs)`), parked & roaming Chaos `SportsCar_Pawn`.
  2. **Enter Portal → Explore Massive 3-Floor Interior (`t = 4.4–15.0 s`, `v_0120`):** Instant 2 km transfer (`X=325.1 → 2323.7 m`), `State: Occupied | AuthOcc=1 | 4 active mapped windows | 5 exterior retention requests`, scenic pan across 3-storey atrium balconies and grand nave approach.
  3. **Mapped Window Parallax, Crouch & Live Persistent Chaos Vehicle (`t = 15.0–29.5 s`, `v_0250`, `v_0267`):** Lateral strafe (`Y = 520.5 ↔ 518.2 m`), close-up window approach, `[CROUCHED]` vertical parallax (`Z = 0.92 → 0.46 m`) while the persistent Chaos `SportsCar_Pawn` (`21.1 km/h`, `4/4` wheels) cruises right across the exterior street (`X = 321.5 m` at `t = 22.25 s`, `v_0267`).
  4. **Exit at Original Geographical Position (`t = 31.6–36.4 s`, `v_0444`):** 180° turn and walk back through `ENT_INT → ENT_EXT` emerging cleanly onto the sunny street (`X=325.4 m, Y=513.6 m`, `Dist=4 m`, `AuthOcc=0`, `Exterior Stream: RELEASED (0 reqs)`) with the live Chaos `SportsCar_Pawn` passing right in front of the house.
  5. **Departure & Complete Interior Unload (`t = 38.8–70.0 s`, `v_0720`):** Walks `88 m` down the road (`Y=428.7 m`), turns back toward the small exterior house as the interior finishes unloading: **`Interior EXP_PG_001 : Unloaded | loaded=False | AuthOcc=0 | Loads=1 Unloads=1 | Exterior Stream : RELEASED (0 reqs) | Registry lookups=6320 (0 scans, 0.350 µs avg)`**.

---

## 6. Technical Handoff Specification (All 9 Required Sections)

### 6.1 All Modified & Created Files

| File | Role / Owner | SHA-256 (Current Rev D) |
| --- | --- | --- |
| `source/amityhorror/TricityPortal.h` | Portal engine & subsystem (**Claude owns**) | `218F4A513528...` (Rev B validated: `84D47391...`) |
| `source/amityhorror/TricityPortal.cpp` | Portal engine & subsystem (**Claude owns**) | `09ADEE393BBD...` (Rev B validated: `CC348E2B...`) |
| `source/amityhorror/TricityBuildingInterior.h` | Authoritative occupancy & fast unload (**Claude owns**) | `473E6F747BA5DD124074A68E4A9A75C90AAA2C7B15CE66902FDBFC71712C92A9` |
| `source/amityhorror/TricityBuildingInterior.cpp` | Authoritative occupancy & fast unload (**Claude owns**) | `BD7D645402C49A10452EFBD834243709F0F7735CB4C3E1F5EE36490C03B663AC` |
| `source/amityhorror/TricityDriveTest.h` | Portal test harness & telemetry hooks | `B082CEA2E08187BBFECD9CBEE4BCDC02D19B597D8EE650635233262F98DF5500` |
| `source/amityhorror/TricityDriveTest.cpp` | Portal telemetry, crouch/fault/cycle events | `B07E2AC579A14B94DD06D53EDD41488343235B095AD4B1D55C243D7448A87E8C` |
| `Config/DefaultEngine.ini` | Added `r.AllowGlobalClipPlane=True` | `3CEF9A8F2D85B7B184CB5219D5A3C916B250B36CE322709...` |
| `WorldCompiler/ows_arch/g1_lab_ue.py` | Isolated G1 lab + WP + `M_TricityPortal` builder | See `CHECKPOINT_MANIFEST.json` |
| `WorldCompiler/ows_arch/g1_hardened_specs.py` | 12-test + 6-stage + continuous demo spec generator | See `CHECKPOINT_MANIFEST.json` |
| `WorldCompiler/ows_arch/g1_analyze_results.py` | Quantitative analyzer + `ProfileGPU` parser | See `CHECKPOINT_MANIFEST.json` |
| `WorldCompiler/ows_arch/g1_record_video.py` | DWM desktop 30 FPS H.264 MP4 recorder | See `CHECKPOINT_MANIFEST.json` |
| `WorldCompiler/ows_arch/build_g1_packaged.ps1` | Isolated G1 Win64 package/cook/stage script | See `CHECKPOINT_MANIFEST.json` |
| `WorldCompiler/ows_arch/run_g1_packaged_suite.py` | Packaged executable validation runner | See `CHECKPOINT_MANIFEST.json` |
| `WorldCompiler/design/EvolvableOpenWorld/registry/portals/EXP_PG_001.json` | G1 portal & 4-window registry manifest | See `CHECKPOINT_MANIFEST.json` |
| `D:/uegame/UnrealJobQueue/*` | Phase 3 & 4 local Unreal job queue & dedup system | Mirrored under checkpoint `tools/UnrealJobQueue/` |

### 6.2 New & Hardened Classes

- **`UTricityPortalSubsystem`** (`UWorldSubsystem`): O(1) `TMap` actor registry (entrances, windows, exterior sources, interior streamers), zero `TActorIterator` hot paths, `FGameModeEvents::OnGameModeLogoutEvent` + `OnDestroyed` disconnect cleanup, Slate `tricity.Portal.DebugHud` runtime HUD, and Claude's `ResolveLogicalLocation` static API.
- **`ATricityExteriorStreamingSource`**: World Partition streaming source keeping the exterior neighborhood loaded while remote interior occupants or active mapped windows hold named retention keys; fixes disabled-vs-completed WP query semantics and provides independent `ValidateExteriorExitReadiness()`.
- **`ATricityPortalWindow`**: Perspective-mapped exterior window using `FMinimalViewInfo::CalculateProjectionMatrixGivenView`, hardware oblique clip plane (`ClipPlaneOffsetCm = 4.0`) + automatic near-plane fallback, `SCS_FinalColorHDR`, `bAlwaysPersistRenderingState = true`, `ExteriorBuildingActor` exclusion, per-capture CPU ms telemetry, and `bBenchmarkOnly` scalability gating.
- **`ATricityPortalEntrance`**: Pedestrian portal volume rejecting `AWheeledVehiclePawn` / non-`ACharacter`, validating destination floor + capsule clearance + post-teleport relocation with automatic rollback on failure, authoritative occupancy handoff, and `PairIdOverride` fault-injection support.
- **`ATricityPersistentTrafficDriver`**: Spawns and autonomously drives a persistent Chaos `SportsCar_Pawn` along exterior road lanes via closed-loop pure-pursuit throttle/steering/brake physics.
- **`FTricityLogicalLocation` & `UTricityPortalTestSubsystem`** *(added by Claude in Rev C/D)*: Shared logical-coordinate struct and command-line perspective test harness (`-TricityPortalFirstPerson`, `-TricityPortalCamProgram`).

### 6.3 Shared Interfaces & Console Variables

- **Logical Coordinate Contract (Portal → Minimap / GPS / Missions / Saves):**
  `FTricityLogicalLocation UTricityPortalSubsystem::ResolveLogicalLocation(const UObject* WorldContextObject, FVector PhysicalLocation)` — resolves remote interior physical coordinates (`+2000 m East`) back to the exterior building's geographic location (`LogicalLocation`), heading offset (`LogicalYawOffset`), and interior-local offset (`InteriorLocal`).
- **Interior Streaming Lifecycle Contract (`ATricityBuildingInterior`):**
  `RequestInteriorNow()`, `CancelLoadOrRequestUnload()`, `RegisterAuthoritativeOccupant(AActor*)`, `UnregisterAuthoritativeOccupant(AActor*)`, `IsReady()`, `GetStreamingState()`.
- **Exterior Retention Contract (`ATricityExteriorStreamingSource`):**
  `AcquireRetention(FName Key)`, `ReleaseRetention(FName Key)`, `ValidateExteriorExitReadiness(FVector ExitLoc, FString& OutReason)`.
- **Runtime Diagnostics & Benchmark CVars:**
  `tricity.Portal.DebugHud [0|1]`, `tricity.Portal.DisableAllWindows [0|1]`, `tricity.Portal.EnableBenchmarkWindows [0|1]`, `tricity.Portal.UpdateHzOverride [0|30|60]`, `tricity.Portal.CaptureSourceMode [0=FinalColorHDR|1=SceneColorHDR]`.

### 6.4 Rendering Configuration Changes

- **`Config/DefaultEngine.ini` (`[/Script/Engine.RendererSettings]`):** Added `r.AllowGlobalClipPlane=True`.
- **`Content/Tricity_UT/GameplayLabs/G1/Materials/M_TricityPortal`:** Unlit emissive material sampling `PortalRT` via `ScreenPosition(ViewportUV)`, scaled by `ExposureScale` and multiplied by `MaterialExpressionEyeAdaptationInverse` to prevent double tonemapping and interior auto-exposure blowout.

### 6.5 Compilation Results

- **Editor Rev B (`UnrealEditor-amityhorror.dll` `4E23AFFC`):** Clean build, 0 errors.
- **Packaged Win64 Development Rev D (`amityhorror.exe` `4616FAF4`):** Compiled via `Build.bat amityhorror Win64 Development -WaitMutex -NoXGE -MaxParallelActions=3` in **98.34 s** (0 errors); cooked, staged, packed (`-pak -iostore -compressed`), and archived `LV_ExpandedInterior_G1_WP` + `L_INT_EXP_PG_001` via `RunUAT.bat BuildCookRun` in **1,049.70 s** (`BUILD SUCCESSFUL`, ExitCode=0).

### 6.6 Runtime Results Summary

- **Editor Rev B (`editor_full` + Claude `run_v41_142803`):** 12/12 functional criteria PASS; 106,926 lookups / 0 fallbacks (`0.429 µs` avg); 46.0 cm crouched vertical parallax; 1.54% RT luminance match; 3.3% final-viewport daylight match.
- **Packaged Win64 Rev D (`packaged_run`):** 12/12 functional criteria PASS; 87,894 lookups / 0 fallbacks (`0.364 µs` avg); 252.68 → 252.01 FPS post-unload parity; 171.76 FPS (1 win @ 30 Hz) / 89.26 FPS (4 wins @ 30 Hz); 949–1,317 MB process RAM.

### 6.7 Remaining Limitations & Actionable Defect / Optimization Reports for Claude

*(Reported for Claude to address under exclusive portal ownership — Antigravity did not edit `TricityPortal.cpp`.)*

1. **Defect — Un-Gated 1 Hz Off-Screen Visibility Probe (`ATricityPortalWindow::Tick`):**
   - *Symptom:* During Stage 4 (2 windows in frustum, `WIN_003` & `WIN_004` off-screen), the `if (!bVisible && SinceProbe > 1.f)` probe still allocates `960×540` render targets for `WIN_003`/`WIN_004` (`+~88 MB` VRAM jump from 1 win → 2 wins) and performs `48–118` off-screen probe captures.
   - *Repro:* Run `spec_benchmark_6stage.json` Stage 4 (`Bench_04_Interior_2_Windows_30Hz`); inspect `portal_summary.windows` for `WIN_003`/`WIN_004` (`rt_w=960, captures=48`).
   - *Recommended Fix:* Gate visibility probing with a cheap CPU frustum/dot-product + distance check before allocating `Target` or triggering `CaptureScene()`.
2. **Performance Opportunity — Synchronized Multi-Window Capture Bursts Depress 1% Lows:**
   - *Symptom:* In Stage 5 (4 active windows), all 4 windows fire on the **exact same frame**, spiking single-frame GPU time to `16.19 ms` (`11.40 ms` across 4 `SceneCapture` passes at 30 Hz) / `26.43 ms` (`19.65 ms` at 60 Hz), dropping 99th-pct steady low FPS from `104.95` (1 win) to `32.26` (4 wins).
   - *Recommended Fix:* Assign deterministic per-window phase offsets (`TimeSinceLastCapture = (WindowIndex * CaptureInterval) / ActiveCount`) so at most 1 window captures per frame; expected to ~2× 99th-percentile lows for 2–4 window interiors.
3. **Observation — Post-Unload DX12 RHI VRAM Pool Retention (`+137 MB`):**
   - *Symptom:* After complete interior unload (`Stage 6`, `State=Unloaded`), packaged DXGI VRAM stays at `981.9 MB` vs `844.8 MB` baseline (while FPS/DC/GPU ms recover 99.7%).
   - *Recommended Check:* Verify whether explicit `Target->ReleaseResource()` in `ATricityPortalWindow::EndPlay` + optional pooled RT reuse across interior buildings bounds VRAM cleanly at city scale.
4. **Test-Hook Note — `TActorIterator` inside `UTricityPortalTestSubsystem` (Rev D):**
   - *Note:* Revision D introduced two `TActorIterator<ATricityPortalWindow>` loops inside the test-only `UTricityPortalTestSubsystem::Tick` (only active when `-TricityPortalCamProgram=` is passed). Production runtime hot paths remain at **0** world-iterator fallbacks (`87,894` O(1) registry hits).

### 6.8 Known Regressions

- **None.** Production `Tricity_Master.umap` untouched; in-place PG interior streaming untouched; post-unload exterior performance recovers to `99.7%` of baseline (`252.68 → 252.01 FPS`, `194.30 → 194.17` 99th-pct low, `234.2 → 229.9` draw calls).

### 6.9 Rollback Instructions

1. **Git Checkpoint Repository (Recommended):** `D:\uegame\amityhorror_build\Checkpoints\20261126_G1_Portal_Checkpoint`
   - Tags: `g1-baseline-pre-v41` (`b3ec634`), `g1-claude-v41` (`10d3c02`), `g1-hardened-revA` (`1f7b3c8`), `g1-validated-editor-revB` (`aa4c5c0`), `g1-handoff-revC` (`fbc9fbc`), `g1-handoff-revD` (`688af1a`).
   - Example rollback to Claude's V4.1 or Rev B:
     ```powershell
     git -C D:\uegame\amityhorror_build\Checkpoints\20261126_G1_Portal_Checkpoint checkout g1-validated-editor-revB -- source/amityhorror/
     Copy-Item D:\uegame\amityhorror_build\Checkpoints\20261126_G1_Portal_Checkpoint\source\amityhorror\* D:\uegame\amityhorror\source\amityhorror\ -Force
     ```
2. **Direct Backup Directory (Preserved Untouched):** `D:\uegame\amityhorror\Saved\TricityBackups\2026-11-26_portal_conflict\` (`original_pre_v41/`, `claude_v41_reconstructed/`, `other_agent_1409/`, `merged_v42/`).
3. **Rendering Config Revert (if disabling global clip plane):** Remove `r.AllowGlobalClipPlane=True` under `[/Script/Engine.RendererSettings]` in `Config/DefaultEngine.ini`; `ATricityPortalWindow` automatically falls back to `ExteriorBuildingActor` exclusion + near-plane clipping.
4. **Recompile Safely (16 GB RAM Host):**
   ```powershell
   & "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development -Project="D:\uegame\amityhorror\amityhorror.uproject" -WaitMutex -NoXGE -MaxParallelActions=3
   ```

---

## 7. Local Unreal Job Queue (`D:\uegame\UnrealJobQueue\`) & Phase 5 Resumption

- **Simulated Verification:** 7/7 isolated tests passed (`test_simulated_queue.py`) covering priority + DAG dependencies, dependency failure cancellation, live-PID lock respect, refusing to clear 2-hour-old `pid=0` locks by age alone, verified dead-PID reclamation, stale source-hash rejection, and Phase 4 dedup cache hits + source-edit invalidation.
- **Live Production Verification:**
  - Automatically detected Claude's Revision D edit while queued and safely cancelled stale Revision C jobs (`g1_pkg_build_revC` + 2 dependents).
  - Executed `g1_pkg_build_revD` and `g1_pkg_validate_revD` atomically under `UNREAL_EXCLUSIVE.lock`, and cleanly interleaved with `antigravity-m3-g1-g2` (`m3_g1g2_gameplaylab_rhd_v2`, `m35_corridor_82a_sukhna_wp_v1`) with zero lock conflicts or preemption.
- **Phase 5 Offline Work Delivered:** [PHASE5_OFFLINE_CONNECTIVITY_MATERIALS_VEHICLES_GPS_AUDIT.md](file:///D:/uegame/amityhorror/WorldCompiler/design/EvolvableOpenWorld/PHASE5_OFFLINE_CONNECTIVITY_MATERIALS_VEHICLES_GPS_AUDIT.md) — ready for Antigravity to resume geographical connectivity, Indian materials, road optimization, vehicles, and GPS gameplay development immediately post-handoff.

# Chaos vehicle lab — status

**Update 2026-11-25 (E enter/exit):**
- Added `UTricityVehicleEnterExitSubsystem` (`source/amityhorror/TricityVehicleEnterExit.*`) for E key get-in/get-out. In the lab maps the player now starts on foot.
- C3 test passes 16/16 in both the editor `-game` session and the cooked exe. C1 was re-run and passes, including the handbrake.
- Details are in the report, §8.
- Still open: `run_menu_probes.ps1`, and a human keyboard session.

**Update 2026-11-25 (later):** resumed and largely completed. Final report: `Saved/TricityCaptures/VehicleLab/VEHICLE_LAB_REPORT.md` (run_03: 11/12 pass; run_04 clean baseline: 10/12 — braking realism plus a C1 handbrake-timing test issue that is fixed but not yet re-run). Still open: C1 handbrake re-run and start-menu probes, both blocked by another agent's uncompiled `Plugins/TricityVehicleInteraction`. Run `run_drive_test.ps1 -Run <n> -Only lab -Scenarios "^C1"` and `run_menu_probes.ps1 -Run <n>` once it builds.

## Original pause notes (historical)

Paused at the user's request to do the Sukhna Lake asset audit first. Nothing below is a final result.

## Root cause of the old "no PlayerStart in lab" failure

`drive_test.py` ran in the editor while a PIE session was already active (the log shows
`LogDebuggerCommands: Repeating last play command: Selected Viewport`, i.e. Play was triggered
outside the script ~4 s after load). `EditorActorSubsystem.get_all_level_actors()` refuses to run
in play mode (`LogUtils: Error: The Editor is currently in a play mode.`) and returns `[]`, so the
script saw no PlayerStart. The lab map itself does contain `LAB_PlayerStart_osm_way_501699866_…_f1`.
Also: `AmityStartMenu.cpp` had been edited after the last DLL build, so `-NoAmityStartMenu` was not compiled in.

## What replaced the Python/PIE approach

* `source/amityhorror/TricityDriveTest.{h,cpp}`: `UTricityDriveTestSubsystem`, a tickable world
  subsystem that exists only when the game is launched with `-TricityDriveTest=<spec.json>`.
  It runs in a real `-game` session (GameMode spawns the car, PlayerController possesses it),
  injects keys through `UGameViewportClient::InputKey`, swallows physical keyboard/gamepad input
  during tests (counted in the results), drives routes with an autopilot, and records telemetry.
* `amityhorror.Build.cs`: added `ChaosVehicles`, `EnhancedInput`.
* `WorldCompiler/vehicle_scenarios.py`: builds routes from the real lane graph.
* `WorldCompiler/vehicle_report.py`: telemetry → REPORT.md / results.json / CSVs (pass/fail offline).
* `WorldCompiler/run_drive_test.ps1`: one-command reproducible run.
* Backups of every pre-existing file changed: `Saved/TricityBackups/2026-11-25_vehiclelab/`.

## Verified so far (run_02, real game session; NOT the final report)

* GameMode `BP_TricityLabGameMode_C` spawns `SportsCar_Pawn_C` exactly at the PlayerStart, which
  `VehiclePlayerController_C` possesses. Skeletal mesh `/Game/Vehicles/SportsCar/SKM_SportsCar`,
  anim BP `SportsCar_AnimBP_C`, 4 wheels (r = 39/40 cm), 1,767 kg, `IMC_Default` active.
* Live key bindings: W/Up throttle, S/Down brake/reverse, A/D steering, Space handbrake,
  **BackSpace reset** (not R), Tab camera, MouseX look.
* Injected keys reach the Chaos component: W→throttle 1.0, A→steer −1, D→+1, S→brake then reverse, Space→handbrake.
* Settles on 4 wheels, rest z 19.7 cm, drift < 0.1 cm/s. The chase camera sits about 6.5 m behind and 2.25 m above the car.
* T1 straight tertiary carriageway (274 m): PASS. 100% on the road mesh, lane-centre error p95 9 cm, no anomalies.
* Braking 49→0 km/h in 0.93 s / 6.1 m = 14.6 m/s² (1.5 g): stops, but unrealistically hard (template tuning).
* Lab map is **not** World Partition. The project caps the frame rate at 60 (`max tick rate 60`).

## Pending (resume steps)

1. A game session started by the Antigravity agent (`Tricity_Master -game`, `TricityPlaySession.log`)
   held `UnrealEditor-amityhorror.dll`, so the last change (steering linearisation + stop phase
   using the handbrake at rest) is **written but not compiled**. Rebuild once no Unreal process runs.
2. `powershell -ExecutionPolicy Bypass -File WorldCompiler\run_drive_test.ps1 -Run run_03`
   (lab + Tricity_Master WP route), then review REPORT.md.
3. Probe-only runs without `-NoAmityStartMenu` to confirm the normal start menu (lab + `1stfloorclass`).
4. Manual keyboard play session + screenshots, then write the final report.

**Update 2026-11-25 (Android):** Android test setup for `Tricity_VehicleLab`; see `WorldCompiler/ANDROID_BUILD.md`.
- Touch controls added: `UTricityTouchControlsSubsystem`. The touch test (C4) passes on Windows.
- Android content cook: 0 errors.
- No APK yet: UE 5.3's Android target platform is not installed in the launcher.
- Changed or added:
  - `Config/DefaultEngine.ini` (Android section appended)
  - `Config/Android/AndroidEngine.ini` and `AndroidGame.ini` (new)
  - `source/amityhorror/TricityTouchControls.*` (new)
  - `TricityDriveTest.*` (synthetic touch events, input-blocker pass-through)
  - `vehicle_scenarios.py` and `vehicle_report.py` (C4)
  - `run_drive_test.ps1` (`-ExtraArgs`)
  - `build_android.ps1` (new)
- Backups: `Saved/TricityBackups/2026-11-25_android/`.

# Tricity Android test build (Tricity_VehicleLab)

Status 2026-11-25: **APK built, installed and running on the phone (VERIFIED).**
- **Phone:** SM-A176B, Mali-G68, Vulkan 1.3.
- **APK:** `D:\uegame\amityhorror_android\Android_ASTC\amityhorror-arm64.apk`, 294 MB.
- **First run:** about 45 fps driving the SportsCar with touch controls; 92 draw calls, 146k triangles.
  Screenshot: `Saved/TricityCaptures/Android/phone_first_launch.png`.

## What you need to do once

1. Open the Epic Games Launcher and go to Library → UE 5.3 → ▾ → Options → Target Platforms.
2. Tick **Android**, then Apply. This is a download of a few GB.
3. Optional, to install on a phone: turn on Developer options → USB debugging, connect the phone by USB, and accept "Allow USB debugging".

## Target phone (checked over adb on 2026-11-25)

| Property | Value |
|---|---|
| Model | Samsung SM-A176B |
| Android | 17 (API 37) |
| CPU | arm64-v8a |
| Chip | Exynos `s5e8535`, Mali GPU |
| Screen | 1080×2340 |
| Free space | 41 GB |
| Page size | 4 KB |

The 4 KB page size matters: UE 5.3's NDK r25b libraries would not load on a phone running 16 KB pages.

The launcher's UE 5.3 install tags were still `starter_content,templates,engine_source`, with no Android. Android had not been added yet.

## Build

```powershell
powershell -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\build_android.ps1            # APK into D:\uegame\amityhorror_android
powershell -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\build_android.ps1 -Install   # APK + adb install
powershell -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\build_android.ps1 -CookOnly  # content check only
powershell -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\build_android.ps1 -InstallOnly  # reinstall the last APK, no build
```

The script sets these paths for its own process only. Nothing is changed system-wide, and short (8.3) names are used.

| Setting | Value |
|---|---|
| `ANDROID_HOME` | `D:\uegame\android-sdk-tricity` (overlay, see below); falls back to `C:\Program Files (x86)\Android\android-sdk` |
| `NDKROOT` | `…\ndk\25.1.8937393` (r25b, which UE 5.3 expects) |
| `JAVA_HOME` | `C:\Program Files\Microsoft\jdk-17.0.12.7-hotspot` |

The machine's `JAVA_HOME` is JDK 21. UE 5.3's Gradle is not expected to run on JDK 21.

## Problems hit on the first APK build (2026-11-25), and their fixes

| Problem | Cause | Fix (in `build_android.ps1`) |
|---|---|---|
| `LLVM ERROR: out of memory` / "paging file is too small" | 16 GB RAM; Incredibuild plus 3 clang jobs | `-ubtargs=-NoXGE -MaxParallelActions=2`. Closing OneDrive (about 2 GB) helped too. |
| Gradle: `Unable to establish loopback connection` | JDK 17 creates AF_UNIX pipe sockets in the temp dir; under `C:\Users\Tushar Yadav\…` connect fails ("Invalid argument") | `JAVA_TOOL_OPTIONS=-Djdk.net.unixdomain.tmpdir=D:\uegame\amityhorror\Intermediate\JavaSockTmp` |
| Gradle: `Failed to install … platforms;android-33` | the Program Files `platforms` folder is admin-only (Users: read), so sdkmanager and Gradle cannot add it | Overlay SDK `D:\uegame\android-sdk-tricity`: junctions to every Program Files SDK folder, plus `platforms\android-33` unpacked from Google's `platform-33-ext3_r03.zip` (SHA-1 `394bc86d…`, checked). Nothing in Program Files was changed. |
| `INSTALL_FAILED_VERIFICATION_FAILURE: Install not allowed` | Samsung Auto Blocker blocks installs over USB | The user turns off Settings → Security and privacy → Auto Blocker (turn it back on afterwards). The script now reports adb failures instead of claiming success. |
| The app stops at "This permission is required to start the game" → Settings → exits | UE 5.3 Development builds require `WRITE_EXTERNAL_STORAGE` at start; Android 13+ never prompts for it, and there's no switch in Settings for it | The script runs `adb shell pm grant` for READ/WRITE_EXTERNAL_STORAGE after install (VERIFIED: the app then reaches the game). Long-term: a Shipping build with `bUseExternalFilesDir=True` drops the requirement. |

## Settings (Android only; Windows builds are unaffected)

- **Package and app settings** (`Config/DefaultEngine.ini` `[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]`):
  - Package `com.tricity.vehiclelab`, display name "Tricity Vehicle Lab".
  - Min SDK 26, target SDK 33.
  - arm64 only; Vulkan and OpenGL ES 3.1.
  - Landscape, fullscreen, data inside the APK.
- **Start map** (`Config/Android/AndroidEngine.ini`): the phone starts in `Tricity_VehicleLab`, not the Amity campus.
- **Cook list** (`Config/Android/AndroidGame.ini`): only `Tricity_VehicleLab`. The script also passes `-map=`.

## Touch controls

`UTricityTouchControlsSubsystem` (`source/amityhorror/TricityTouchControls.*`) is on for Android and iOS. On Windows, turn it on with `-TricityTouchControls`.

- **Left:** a thumbstick that steers the car (Gamepad_LeftX) and walks the character (Left2D).
- **Right:** buttons that press the keyboard keys:

  | Button | Key |
  |---|---|
  | GAS | W |
  | BRAKE/REVERSE | S |
  | HANDBRAKE (JUMP on foot) | Space |
  | GET IN / GET OUT | E |
  | RESET | BackSpace |

- The radar is hidden because it sits where the thumbstick goes.
- **Tested on Windows (run_06_touch, `C4_touch_buttons`, PASS):** real Slate touch events were sent onto the buttons.
  - GAS → throttle 100% of frames, reaching 75 km/h.
  - BRAKE → brake or reverse 100%.
  - Two fingers (GAS + HANDBRAKE) → both active 100%.
  - GET OUT / GET IN → exited and entered.
- **Not testable on Windows:** the thumbstick. The engine only draws it on touch devices.

## Android content cook (verified 2026-11-25, `-CookOnly`)

- **Result:** 3,765 packages, **0 errors**, in about 19 min. That includes the first-time compile of mobile shaders (Vulkan and ES 3.1).
- **Warnings:** all 459 are the known UE 5.4 `Scene_RoadsideConstruction` packages that a 5.3 cook skips. None come from Tricity content.
- **Cooked:** the walker, both input mapping contexts and the virtual-joystick textures. Output is in `Saved/Cooked/Android_ASTC`, 421 MB including engine content.
- **Size:** SportsCar textures 125 MB. `1stfloorclass` (the Windows default map, cooked because the cooker reads the host config) plus its furniture and logo take about 120 MB.
  - Trimming both later would roughly halve the APK. Ways to do that: limit mobile texture size for the car, and keep the default map out of the Android cook.

## Not yet verified

- **Gameplay on the phone:** a full play session (heat, frame rate over time, the start menu with touch, the GET OUT / walk loop).
- **On-screen warning:** the phone shows a red dev warning: "On mobile the SkyAtmosphere component needs a mesh with a material tagged as IsSky". The lab's sky needs a mobile sky dome; until then the sky is a flat colour on the phone.
- **APK size:** trimming (SportsCar textures, the `1stfloorclass` default map) is still to do.
- Lighting and materials on the mobile renderer. Lumen and virtual shadow maps do not exist on mobile, so the lab will look flatter.

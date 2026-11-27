# Tricity Android test build: Tricity_VehicleLab only, arm64, ASTC textures, data inside the APK.
#
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\build_android.ps1 -CookOnly   # content check, works now
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\build_android.ps1             # APK (needs Android in the launcher)
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\build_android.ps1 -Install    # APK, then adb install to a USB phone
#
# Android settings live in Config/DefaultEngine.ini [/Script/AndroidRuntimeSettings.AndroidRuntimeSettings],
# Config/Android/AndroidEngine.ini (phone starts in the vehicle lab) and Config/Android/AndroidGame.ini (cook list).
# SDK / NDK / JDK paths are set for this process only; nothing is changed system-wide.
param(
    [switch]$CookOnly,
    [switch]$Install,
    [switch]$InstallOnly,          # skip the build; install the last APK under $OutDir
    [string]$Map = "/Game/Tricity_UT/Simulation/Tricity_VehicleLab",
    [string]$OutDir = "D:\uegame\amityhorror_android",
    [int]$MaxParallel = 2          # 16 GB PC: more parallel compiles exhaust the page file (C1076/C3859, LLVM OOM)
)
$ErrorActionPreference = "Stop"
$Project = "D:\uegame\amityhorror\amityhorror.uproject"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
# Project-local SDK overlay: junctions to the Program Files SDK + platforms\android-33 as a real folder.
# The Program Files "platforms" folder is admin-only, so sdkmanager/Gradle cannot add android-33 there (2026-11-25).
$Sdk = "D:\uegame\android-sdk-tricity"
if (-not (Test-Path "$Sdk\platforms\android-33\android.jar")) { $Sdk = "C:\Program Files (x86)\Android\android-sdk" }
$Ndk = Join-Path $Sdk "ndk\25.1.8937393"          # UE 5.3 expects NDK r25b
$Jdk = "C:\Program Files\Microsoft\jdk-17.0.12.7-hotspot"   # UE 5.3's Gradle does not run on JDK 21
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\Android"
New-Item -ItemType Directory -Force $LogDir | Out-Null
$Stamp = Get-Date -Format "yyyyMMdd_HHmmss"

# Android tools are fragile with spaces in paths: use 8.3 short names.
function Get-ShortPath([string]$p) { (New-Object -ComObject Scripting.FileSystemObject).GetFolder($p).ShortPath }
foreach ($p in @($Sdk, $Ndk, $Jdk)) { if (-not (Test-Path $p)) { throw "missing: $p" } }
$env:ANDROID_HOME = Get-ShortPath $Sdk
$env:ANDROID_SDK_ROOT = $env:ANDROID_HOME
$env:NDKROOT = Get-ShortPath $Ndk
$env:NDK_ROOT = $env:NDKROOT
$env:JAVA_HOME = Get-ShortPath $Jdk
$env:PATH = "$($env:JAVA_HOME)\bin;$($env:ANDROID_HOME)\platform-tools;$env:PATH"
# JDK 17 on Windows builds NIO pipes from AF_UNIX sockets in the temp dir; under this user profile
# ("C:\Users\Tushar Yadav\...") connect fails with "Invalid argument" and Gradle dies with
# "Unable to establish loopback connection". A space-free socket dir fixes it (verified 2026-11-25).
$JavaSockDir = "D:\uegame\amityhorror\Intermediate\JavaSockTmp"
New-Item -ItemType Directory -Force $JavaSockDir | Out-Null
$env:JAVA_TOOL_OPTIONS = "-Djdk.net.unixdomain.tmpdir=$JavaSockDir"
Write-Host "ANDROID_HOME=$env:ANDROID_HOME`nNDKROOT=$env:NDKROOT`nJAVA_HOME=$env:JAVA_HOME"

if (Get-Process -Name UnrealEditor, UnrealEditor-Cmd -ErrorAction SilentlyContinue) {
    Write-Warning "Another Unreal process is running; the cook may be slower or hit a locked file."
}

if ($InstallOnly) { $Install = $true }

if ($CookOnly) {
    # Content check only: cooks the map for Android (ASTC) into Saved/Cooked/Android_ASTC. No APK.
    $log = Join-Path $LogDir "cook_android_$Stamp.log"
    & "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $Project -run=cook -targetplatform=Android_ASTC "-map=$Map" `
        -unattended -nop4 -noxgeshadercompile -utf8output "-abslog=$log"
    $code = $LASTEXITCODE
    Write-Host "cook exit code $code, log $log"
    exit $code
}

if (-not $InstallOnly) {
if (-not (Test-Path "$Engine\Binaries\Android\UnrealGame.target")) {
    throw ("UE 5.3 Android support is not installed ($Engine\Binaries\Android\UnrealGame.target missing). " +
           "Epic Games Launcher > Library > UE 5.3 > Options > Target Platforms > tick Android > Apply. " +
           "Use -CookOnly to check the content without it.")
}

$log = Join-Path $LogDir "buildcookrun_android_$Stamp.log"
$uat = @("BuildCookRun", "-project=$Project", "-platform=Android", "-cookflavor=ASTC", "-clientconfig=Development",
         "-build", "-cook", "-stage", "-package", "-pak", "-archive", "-archivedirectory=$OutDir",
         "-map=$Map", "-AdditionalCookerOptions=-noxgeshadercompile", "-nop4", "-unattended", "-utf8output", "-nocompileeditor",
         "-ubtargs=-NoXGE -MaxParallelActions=$MaxParallel")   # Incredibuild + 3 clang jobs ran out of page file
& "$Engine\Build\BatchFiles\RunUAT.bat" @uat 2>&1 | Tee-Object -FilePath $log
$code = $LASTEXITCODE
Write-Host "BuildCookRun exit code $code, log $log"
if ($code -ne 0) { exit $code }
}

$apk = Get-ChildItem -Recurse -Filter *.apk $OutDir | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $apk) { throw "no APK found under $OutDir" }
Write-Host ("APK: {0} ({1:N0} MB)" -f $apk.FullName, ($apk.Length / 1MB))

if ($Install) {
    $devices = (& adb devices) | Select-Object -Skip 1 | Where-Object { $_ -match "\tdevice$" }
    if (-not $devices) { throw "no phone found by adb (USB debugging on, cable connected, 'Allow USB debugging' accepted?)" }
    $out = (cmd /c "adb install -r `"$($apk.FullName)`" 2>&1") | Out-String   # cmd merges stderr (PS 5.1 + Stop would throw)
    Write-Host $out
    if ($LASTEXITCODE -ne 0 -or $out -notmatch "Success") {
        if ($out -match "INSTALL_FAILED_VERIFICATION_FAILURE|Install not allowed") {
            Write-Warning ("The phone blocked the USB install. Samsung: Settings > Security and privacy > Auto Blocker > off " +
                           "(it blocks app installs over USB); Developer options > 'Verify apps over USB' off. Then rerun with -InstallOnly.")
        }
        throw "adb install failed"
    }
    # UE 5.3 Development builds demand WRITE_EXTERNAL_STORAGE at start (UEDeployAndroid: StartupPermissions). Android 13+
    # never shows a prompt for it, so the splash loops on "permission required" -> Settings -> exit. Granting it over
    # adb works (verified 2026-11-25 on SM-A176B, Android 17 / API 37). A Shipping build with bUseExternalFilesDir drops it.
    foreach ($perm in "android.permission.WRITE_EXTERNAL_STORAGE", "android.permission.READ_EXTERNAL_STORAGE") {
        cmd /c "adb shell pm grant com.tricity.vehiclelab $perm 2>&1" | Out-Null
    }
    Write-Host "installed; storage permission granted; open 'Tricity Vehicle Lab' on the phone"
}

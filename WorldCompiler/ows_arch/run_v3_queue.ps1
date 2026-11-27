# Queued Unreal work for PG_Streaming_V3 (2026-11-26). Waits for the shared lock, then:
#   1 views spec on the UNPATCHED B1 install (diagnose the early exit seen on B1+P2)
#   2 compile amityhorrorEditor with the V3 streamer; on failure restore the original source and recompile (never leave the shared
#     project broken for Antigravity)
#   3 HLOD Python API probe (probe-first rule before the V5 lab)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Lock = "$Here\unreal_lock.ps1"
$Ev = "D:\uegame\amityhorror_build\ShippingEvidence\v3_queue"
New-Item -ItemType Directory -Force $Ev | Out-Null
function WaitLock { $t0 = Get-Date; while ((Test-Path D:\uegame\UNREAL_EXCLUSIVE.lock) -and ((Get-Date) - $t0).TotalMinutes -lt 240) { Start-Sleep -Seconds 20 }; if (Test-Path D:\uegame\UNREAL_EXCLUSIVE.lock) { throw "lock still held after 4 h" } }
WaitLock
"=== 1 views on unpatched B1"
$run = "D:\uegame\amityhorror_build\ShippingEvidence\runtime\B1_views"
& $Py "$Here\eow_runtime_specs.py" $run views
& powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_pkg_test.ps1" -Package "D:\uegame\amityhorror_build\Installed\B1_pristine" -Spec "$run\spec_views.json" -Label views_B1
"views_B1 exit $LASTEXITCODE; shots: " + ((Get-ChildItem "$run\views\shots" -ErrorAction SilentlyContinue | ForEach-Object Name) -join ", ")
"=== 2 compile editor with the V3 streamer"
WaitLock
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "compile amityhorrorEditor (V3 interior streamer)"
if ($LASTEXITCODE -ne 0) { throw "lock busy" }
try {
    & "$Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 | Tee-Object "$Ev\compile_editor.log" | Select-Object -Last 15
    $ok = ($LASTEXITCODE -eq 0)
    "compile exit $LASTEXITCODE"
    if (-not $ok) {
        "compile FAILED - restoring the original streamer source and recompiling"
        $B = "D:\uegame\amityhorror\Saved\TricityBackups\2026-11-26_streamingV3"
        Copy-Item "D:\uegame\amityhorror\source\amityhorror\TricityBuildingInterior.cpp" "$B\TricityBuildingInterior.cpp.v3_failed" -Force
        Copy-Item "D:\uegame\amityhorror\source\amityhorror\TricityBuildingInterior.h" "$B\TricityBuildingInterior.h.v3_failed" -Force
        Copy-Item "$B\TricityBuildingInterior.cpp.orig" "D:\uegame\amityhorror\source\amityhorror\TricityBuildingInterior.cpp" -Force
        Copy-Item "$B\TricityBuildingInterior.h.orig" "D:\uegame\amityhorror\source\amityhorror\TricityBuildingInterior.h" -Force
        & "$Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 | Tee-Object "$Ev\compile_editor_restore.log" | Select-Object -Last 5
        "restore compile exit $LASTEXITCODE"
    }
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
"=== 3 HLOD API probe"
WaitLock
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "HLOD python API probe"
if ($LASTEXITCODE -ne 0) { throw "lock busy" }
try {
    $p = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList @("`"$Proj`"", "-ExecutePythonScript=`"D:/uegame/amityhorror/WorldCompiler/ows_arch/probe_hlod_api.py`"",
        "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-abslog=`"$Ev\probe_hlod.log`"") -PassThru -NoNewWindow -Wait
    "probe exit $($p.ExitCode)"
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
Get-Content "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\probe_hlod.json" -ErrorAction SilentlyContinue | Select-Object -First 5
"queue done"

# One fix cycle: editor module compile -> rebuild representative assets + maps -> re-verify (lodlab, street, drive).
param([string]$Run = "verify_02")
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
if (Get-Process | Where-Object { $_.ProcessName -match 'UnrealEditor|amityhorror' }) { throw "Unreal/game running; not starting." }
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$log = "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\batches\editor_compile_$(Get-Date -Format HHmmss).log"
& "$Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=D:\uegame\amityhorror\amityhorror.uproject" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 |
    Tee-Object -FilePath $log | Select-Object -Last 4
if ($LASTEXITCODE -ne 0) { throw "editor compile failed - $log" }
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_batches.ps1") -Batches "rep6:FORCE=1,con4:FORCE=1,lodlab,refstreet"
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_verification.ps1") -Run $Run -Steps "lodlab,street,drive"

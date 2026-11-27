# Priority 2 re-run after harness/route fixes: editor module compile (under the lock) -> street views + walks + drives -> evidence.
param([string]$Verify = ("verify_" + (Get-Date -Format "yyyyMMdd_HHmm") + "_p2"))
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
if (Test-Path "D:\uegame\UNREAL_EXCLUSIVE.lock") { throw "lock file present; waiting for its release" }
if (Get-Process | Where-Object { $_.ProcessName -match 'UnrealEditor|amityhorror' }) { throw "an Unreal/game process is running" }
$Lock = Join-Path $Here "unreal_lock.ps1"
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "editor module compile (TricityDriveTest)"
if ($LASTEXITCODE -ne 0) { throw "lock busy" }
try {
    $log = "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\batches\editor_compile_$(Get-Date -Format HHmmss).log"
    & "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=D:\uegame\amityhorror\amityhorror.uproject" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 |
        Tee-Object -FilePath $log | Select-Object -Last 3
    if ($LASTEXITCODE -ne 0) { throw "editor compile failed - $log" }
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_verification.ps1") -Run $Verify -Steps "street,drive"
if ($LASTEXITCODE -ne 0) { throw "runtime verification failed" }
& "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe" (Join-Path $Here "verify_report.py") "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\$Verify"
"done: $Verify"

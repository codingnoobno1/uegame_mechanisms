# Phase 4A step 2: interior extraction for the 3 enterable pilot buildings. Stops at the first failed gate.
param([string]$Verify = ("verify_" + (Get-Date -Format "yyyyMMdd_HHmm") + "_extract"))
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
if (Test-Path "D:\uegame\UNREAL_EXCLUSIVE.lock") { throw "lock file present; waiting for its release" }
if (Get-Process | Where-Object { $_.ProcessName -match 'UnrealEditor|amityhorror' }) { throw "an Unreal/game process is running" }
$Run = "ows-" + (Get-Date -Format "yyyyMMdd-HHmmss") + "-int"
function Step($title, [scriptblock]$b) { "=== $title"; & $b; if ($LASTEXITCODE -ne 0) { throw "gate failed: $title" } }
$RB = Join-Path $Here "run_batches.ps1"
Step "stage build: 3 shells + 3 interiors ($Run)" { & powershell -NoProfile -ExecutionPolicy Bypass -File $RB -RunId $Run -Batches "enterable3:STAGE=1" }
Step "validate after reload + promote" { & powershell -NoProfile -ExecutionPolicy Bypass -File $RB -RunId "$Run-val" -Batches "validate:STAGE_RUN_ID=$Run;PROMOTE=1;VALIDATE_BATCHES=enterable3" }
Step "interior levels + map updates" { & powershell -NoProfile -ExecutionPolicy Bypass -File $RB -RunId "$Run-maps" -Batches "interior_levels,pilot_interiors,refstreet:MAP_ONLY=1" }
Step "runtime: street views + walks into PG/house/shop ($Verify)" { & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_verification.ps1") -Run $Verify -Steps "street" }
Step "evidence" { & "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe" (Join-Path $Here "verify_report.py") "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\$Verify" }
"done: run $Run, evidence Saved\TricityCaptures\OWS_Phase3A\$Verify\report"

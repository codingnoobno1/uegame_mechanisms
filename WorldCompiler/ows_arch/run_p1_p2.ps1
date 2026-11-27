# Phase 3A recovery, Priorities 1-2 in one chain. Stops at the first gate that fails.
#   1. stage-build the 10 representative assets (production untouched)
#   2. validate after reload in a fresh editor process; promote only assets that pass every check
#   3. rebuild the LOD lab + reference-street maps against the promoted assets
#   4. runtime verification: forced LOD0-3 lab, street views, walks into PG/house/shop, five drives (+ Insights trace)
#   5. evidence tables (view_metrics.csv, route_results.csv, contact sheets)
# Refuses to start while ANY lock file exists (also a stale one): Antigravity releases it, we never take it over.
param([string]$Verify = ("verify_" + (Get-Date -Format "yyyyMMdd_HHmm")))
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
if (Test-Path $LockFile) { $l = Get-Content $LockFile -Raw | ConvertFrom-Json; throw "lock file present (owner=$($l.owner), purpose=$($l.purpose)); waiting for its release" }
if (Get-Process | Where-Object { $_.ProcessName -match 'UnrealEditor|amityhorror' }) { throw "an Unreal/game process is running" }
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Run = "ows-" + (Get-Date -Format "yyyyMMdd-HHmmss")
function Step($title, [scriptblock]$b) { "=== $title"; & $b; if ($LASTEXITCODE -ne 0) { throw "gate failed: $title" } }
Step "stage build ($Run)" { & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_batches.ps1") -RunId $Run -Batches "rep6:STAGE=1,con4:STAGE=1" }
Step "validate + promote" { & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_batches.ps1") -RunId "$Run-val" -Batches "validate:STAGE_RUN_ID=$Run;PROMOTE=1" }
Step "maps" { & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_batches.ps1") -RunId "$Run-maps" -Batches "lodlab,refstreet" }
Step "runtime verification ($Verify)" { & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Here "run_verification.ps1") -Run $Verify -Steps "lodlab,street,drive" }
Step "evidence" { & $Py (Join-Path $Here "verify_report.py") "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\$Verify" }
"done: run $Run, evidence Saved\TricityCaptures\OWS_Phase3A\$Verify\report"

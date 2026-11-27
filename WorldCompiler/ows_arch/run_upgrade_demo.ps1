# Phase 4A doc 27 Area D: upgrade demo on one PG. Each version = one independent change -> cook -> patch vs the previous version.
# Measured at package level (what UAT -generatepatch does internally): hash every cooked file, diff against the previous version,
# build the patch pak from exactly the changed/added files with UnrealPak. v1 is cooked twice to measure cook noise.
# (UE 5.3 UAT staging ignores -CookOutputDir, so its own pak/patch steps saw no project content - verified 2026-11-26.)
# Cook output: D:\uegame\amityhorror_build\EOW_Demo\Cooked (never the project's Saved\Cooked used by the user's game).
param([string]$Building = "ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7")
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Root = "D:\uegame\amityhorror_build\EOW_Demo"
$Reg = "D:\uegame\amityhorror\WorldCompiler\design\EvolvableOpenWorld\registry"
$Lock = Join-Path $Here "unreal_lock.ps1"
$RB = Join-Path $Here "run_batches.ps1"
$Ov = "$Reg\overrides\$Building.json"
New-Item -ItemType Directory -Force $Root, "$Root\evidence", "$Root\paks" | Out-Null
if (Test-Path "D:\uegame\UNREAL_EXCLUSIVE.lock") { throw "lock file present; waiting for its release" }
if (Get-Process | Where-Object { $_.ProcessName -match 'UnrealEditor|amityhorror' }) { throw "an Unreal/game process is running" }
function Batches($id, $spec) { & powershell -NoProfile -ExecutionPolicy Bypass -File $RB -RunId $id -Batches $spec; if ($LASTEXITCODE -ne 0) { throw "batch failed: $spec" } }
function Cook($tag) {
    $log = "$Root\evidence\cook_$tag.log"
    $a = @("BuildCookRun", "-project=$Proj", "-noP4", "-platform=Win64", "-clientconfig=Development", "-skipbuild", "-nocompileeditor", "-cook",
           "-map=/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_Lab", "-CookOutputDir=$Root\Cooked", "-AdditionalCookerOptions=-noxgeshadercompile", "-unattended", "-utf8output")
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "EOW demo cook $tag"
    if ($LASTEXITCODE -ne 0) { throw "lock busy" }
    $code = 1
    try { & "$Engine\Build\BatchFiles\RunUAT.bat" @a 2>&1 | Tee-Object -FilePath $log | Out-Null; $code = $LASTEXITCODE }
    finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
    if ($code -ne 0) { throw "cook $tag failed (exit $code) - $log" }
    # cook-noise fix (doc 19): UE 5.3 writes the shared shader archives in async-completion order; rewrite them in a fixed order
    # (content verified identical, runtime-checked 2026-11-26) before anything hashes, stages or paks the cooked files.
    & $Py (Join-Path $Here "shader_archive_tool.py") canonicalize "$Root\Cooked\amityhorror" | Tee-Object -FilePath "$Root\evidence\canonicalize_$tag.txt"
    if ($LASTEXITCODE -ne 0) { throw "shader archive canonicalize failed after cook $tag" }
    & $Py (Join-Path $Here "upgrade_demo_report.py") snapshot $Root $tag
}
function Patch($tag, $base) { & $Py (Join-Path $Here "upgrade_demo_report.py") patch $Root $tag $base }
$t0 = Get-Date
"=== reset to v1 state (no override, unfurnished interior, no mission)"
if (Test-Path $Ov) { Remove-Item $Ov }
$r = "eow-reset-" + (Get-Date -Format "HHmmss")
Batches $r "enterable3:STAGE=1;ONLY_ID=$Building;EXTERIOR_ONLY=1"
Batches "$r-val" "validate:STAGE_RUN_ID=$r;PROMOTE=1;VALIDATE_BATCHES=enterable3"
Batches "$r-lvl" "interior_levels:ONLY_ID=$Building,eowlab:ONLY_ID=$Building"
"=== v1 baseline, cooked twice (cook noise)"
Cook "v1"
Cook "v1b"
Patch "v1b" "v1"
"=== v2 interior-only: furniture package"
& $Py (Join-Path $Here "furnish_planner.py") $Building 2
Batches "eow-v2" "interior_levels:ONLY_ID=$Building;FURNITURE_PKG=$Reg\furniture\${Building}_v2.json"
Cook "v2"; Patch "v2" "v1b"
"=== v3 exterior-only: override data (solar heater, AC units, palette) - contract must not change"
New-Item -ItemType Directory -Force "$Reg\overrides" | Out-Null
$json = @{ building_id = $Building; version = 1; reason = "upgrade demo v3: exterior-only improvement"; fields = @{ solar_heater = $true; ac_units_front = 3; palette_variant = 0 } } | ConvertTo-Json
[System.IO.File]::WriteAllText($Ov, $json, (New-Object System.Text.UTF8Encoding $false))
& $Py (Join-Path $Here "aperture_compiler.py") | Select-String "attached_pg"
$r = "eow-v3-" + (Get-Date -Format "HHmmss")
Batches $r "enterable3:STAGE=1;ONLY_ID=$Building;EXTERIOR_ONLY=1"
Batches "$r-val" "validate:STAGE_RUN_ID=$r;PROMOTE=1;VALIDATE_BATCHES=enterable3"
Cook "v3"; Patch "v3" "v2"
"=== v4 mission content: separate level + streamer in the lab map"
Batches "eow-v4" "eow_mission:ONLY_ID=$Building"
Cook "v4"; Patch "v4" "v3"
& $Py (Join-Path $Here "upgrade_demo_report.py") report $Root
"total {0:N0} min" -f ((Get-Date) - $t0).TotalMinutes

# Tricity V4.1 G1 resume runner: window fix (shell hiding + near clip + RT diagnostics), hardened portal transfer, return walk.
# Resumable: skips the compile when the module DLL is newer than the portal sources; never rebuilds/regenerates the lab maps.
# Waits for D:\uegame\UNREAL_EXCLUSIVE.lock (acquire only; never takes over a live lock).
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\ows_arch\run_g1_v41.ps1 [-WaitMinutes 240] [-SkipViews]
param([int]$WaitMinutes = 240, [switch]$SkipViews, [switch]$ForceCompile, [int]$Walk = 3)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Lock = "$Here\unreal_lock.ps1"
$Ev = "D:\uegame\amityhorror_build\V4_G1"
$Map = "/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP"
$Ck = "D:\uegame\amityhorror\WorldCompiler\design\PG_Streaming_V4\checkpoint.json"

function Checkpoint($stage, $status, $extra = @{}) {
    $o = [ordered]@{ updated_utc = (Get-Date).ToUniversalTime().ToString("o"); stage = $stage; status = $status; runner = "run_g1_v41.ps1" }
    foreach ($k in $extra.Keys) { $o[$k] = $extra[$k] }
    New-Item -ItemType Directory -Force (Split-Path $Ck) | Out-Null
    ($o | ConvertTo-Json -Depth 5) | Set-Content -Encoding utf8 $Ck
}
function Locked($purpose, [scriptblock]$body) {
    $deadline = (Get-Date).AddMinutes($WaitMinutes)
    while ($true) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose $purpose | Out-Null
        if ($LASTEXITCODE -eq 0) { break }
        if ((Get-Date) -gt $deadline) { throw "lock still busy after $WaitMinutes min ($purpose)" }
        "$(Get-Date -Format HH:mm:ss) lock busy - waiting ($purpose)"
        Start-Sleep -Seconds 60
    }
    try { & $body } finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" | Out-Null }
}

$dll = "D:\uegame\amityhorror\Binaries\Win64\UnrealEditor-amityhorror.dll"
$srcs = Get-ChildItem "D:\uegame\amityhorror\source\amityhorror\TricityPortal.*"
$needCompile = $ForceCompile -or -not (Test-Path $dll) -or (($srcs | Measure-Object LastWriteTime -Maximum).Maximum -gt (Get-Item $dll).LastWriteTime)
if ($needCompile) {
    Checkpoint "compile" "waiting_for_lock"
    Locked "compile editor (G1 V4.1 portal fix)" {
        Checkpoint "compile" "running"
        & "$Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 | Tee-Object "$Ev\compile_v41.log" | Select-Object -Last 8
        if ($LASTEXITCODE -ne 0) { Checkpoint "compile" "FAILED" @{ log = "$Ev\compile_v41.log" }; throw "compile failed - see $Ev\compile_v41.log" }
    }
    Checkpoint "compile" "done"
} else { "compile: DLL newer than portal sources - skipped" }

$run = "$Ev\run_v41_$(Get-Date -Format HHmmss)"
& $Py "$Here\g1_specs.py" $run
$diag = "$run\diag".Replace('\', '/')
Checkpoint "walk_v2" "waiting_for_lock" @{ run = $run }
Locked "G1 V4.1 walk v2 + window diagnostics" {
    Checkpoint "walk_v2" "running" @{ run = $run }
    & powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_ows_test.ps1" -Map $Map -Spec "$run\spec_walk_v$Walk.json" -Label "g1_walk_v$Walk" -OnFoot -ExtraArgs "-TricityPortalDiag=$diag"
}
Checkpoint "walk_v2" "done" @{ run = $run }
if (-not $SkipViews) {
    Locked "G1 V4.1 street views" {
        & powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_ows_test.ps1" -Map $Map -Spec "$run\spec_views.json" -Label g1_views
    }
}
Checkpoint "evidence" "collected" @{ run = $run }
"=== log evidence"
Select-String -Path "$run\game_g1_walk_v$Walk.log" -Pattern "\[TricityInterior\]|\[TricityPortal\]" | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' } | Select-Object -First 120
"diag: " + ((Get-ChildItem $run\diag -ErrorAction SilentlyContinue | ForEach-Object Name) -join ", ")
"shots: " + ((Get-ChildItem -Recurse "$run" -Filter *.png | ForEach-Object Name) -join ", ")
"evidence: $run"

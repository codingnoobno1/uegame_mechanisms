# Reproducible Chaos vehicle drive test (real game session, not PIE / Simulate).
#
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\run_drive_test.ps1 -Run run_02
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\run_drive_test.ps1 -Run run_02 -Only lab
#
# 1. vehicle_scenarios.py writes spec_lab.json / spec_wp.json from the compiled lane graph.
# 2. UnrealEditor.exe -game loads the map; UTricityDriveTestSubsystem (C++, active only with
#    -TricityDriveTest=) drives the possessed Chaos car and writes raw_results.json + screenshots.
# 3. nvidia-smi samples GPU load / VRAM once a second while the game runs.
# 4. vehicle_report.py turns the raw telemetry into REPORT.md, results.json and CSVs.
param(
    [string]$Run = "run_latest",
    [ValidateSet("all", "lab", "wp")][string]$Only = "all",
    [string]$Res = "1600x900",
    [string]$Scenarios = "",       # optional regex: keep only matching scenario names (e.g. "^C1")
    [string]$ExtraArgs = ""        # extra game arguments, e.g. "-TricityTouchControls" for C4
)
$ErrorActionPreference = "Stop"
$Project = "D:\uegame\amityhorror\amityhorror.uproject"
$Editor = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$RunDir = Join-Path "D:\uegame\amityhorror\Saved\TricityCaptures\VehicleLab" $Run
$ResX, $ResY = $Res.Split("x")

if (Get-Process -Name UnrealEditor -ErrorAction SilentlyContinue) {
    Write-Warning "An UnrealEditor process is already running; the test starts its own game process anyway."
}
python (Join-Path $Here "vehicle_scenarios.py") --out $RunDir
if ($LASTEXITCODE -ne 0) { throw "vehicle_scenarios.py failed" }
if ($Scenarios) {
    foreach ($k in @("lab", "wp")) {
        $f = Join-Path $RunDir "spec_$k.json"
        $j = Get-Content $f -Raw | ConvertFrom-Json
        $j.scenarios = @($j.scenarios | Where-Object { $_.name -match $Scenarios })
        $j | ConvertTo-Json -Depth 12 -Compress | Out-File -Encoding ascii $f
    }
}

$Maps = @{
    lab = @{ Map = "/Game/Tricity_UT/Simulation/Tricity_VehicleLab"; Extra = "" }
    # Master world has its own GameMode; the URL option swaps in the lab GameMode for this session only.
    wp  = @{ Map = "/Game/Tricity_UT/MasterWorld/Tricity_Master?game=/Game/Tricity_UT/Simulation/BP_TricityLabGameMode.BP_TricityLabGameMode_C"; Extra = "" }
}
foreach ($k in @("lab", "wp")) {
    if ($Only -ne "all" -and $Only -ne $k) { continue }
    $Spec = Join-Path $RunDir "spec_$k.json"
    $Log = Join-Path $RunDir "game_$k.log"
    $Gpu = Join-Path $RunDir "gpu_$k.csv"
    $smi = Start-Process -FilePath "nvidia-smi" -ArgumentList "--query-gpu=timestamp,utilization.gpu,memory.used,memory.total,power.draw,clocks.gr", "--format=csv", "-lms", "1000", "-f", $Gpu -PassThru -WindowStyle Hidden
    $args = @("`"$Project`"", $Maps[$k].Map, "-game", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-NoAmityStartMenu",
              "-TricityDriveTest=$($Spec.Replace('\','/'))", "-unattended", "-nosplash", "-noxgeshadercompile", "-nosound", "-log", "-abslog=`"$Log`"")
    if ($ExtraArgs) { $args += $ExtraArgs.Split(" ", [System.StringSplitOptions]::RemoveEmptyEntries) }
    # record other Unreal processes sharing the GPU/CPU during this run (perf numbers are only clean if none)
    Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' or Name='UnrealEditor-Cmd.exe'" |
        ForEach-Object { "{0} {1}" -f $_.ProcessId, $_.CommandLine } | Out-File -Encoding utf8 (Join-Path $RunDir "concurrent_unreal_$k.txt")
    if (-not (Test-Path (Join-Path $RunDir "concurrent_unreal_$k.txt"))) { "" | Out-File -Encoding utf8 (Join-Path $RunDir "concurrent_unreal_$k.txt") }
    Write-Host "[$k] launching $($Maps[$k].Map)"
    $t0 = Get-Date
    $p = Start-Process -FilePath $Editor -ArgumentList $args -PassThru
    # UE 5.3 sometimes hangs in module shutdown after the harness has written its results;
    # once raw_results.json says complete, give the process 45 s to exit and then stop it.
    $raw = Join-Path $RunDir "$k/raw_results.json"
    $doneAt = $null
    while (-not $p.HasExited) {
        Start-Sleep -Seconds 5
        if (-not $doneAt -and (Test-Path $raw) -and ((Get-Content $raw -Raw) -match '"complete":\s*true')) { $doneAt = Get-Date }
        if ($doneAt -and ((Get-Date) - $doneAt).TotalSeconds -gt 45) {
            Write-Warning "[$k] game hung after writing results; stopping PID $($p.Id)"
            Stop-Process -Id $p.Id -Force; "hung_after_done" | Out-File -Encoding utf8 (Join-Path $RunDir "exit_note_$k.txt"); break
        }
    }
    Stop-Process -Id $smi.Id -ErrorAction SilentlyContinue
    Write-Host ("[$k] game exited with code {0} after {1:N0} s" -f $p.ExitCode, ((Get-Date) - $t0).TotalSeconds)
}
python (Join-Path $Here "vehicle_report.py") --run $RunDir

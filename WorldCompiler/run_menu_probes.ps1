# Regression probe: normal gameplay must still show the Amity start menu (i.e. WITHOUT -NoAmityStartMenu).
#
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\run_menu_probes.ps1 -Run run_04
#
# Each probe launches a real game session with the drive-test harness in probe-only mode: it records the
# GameMode, pawn, whether the UAmityStartMenu subsystem exists, whether the menu is open and whether the
# world is paused, takes one screenshot and exits. The harness never presses a key in probe mode.
param([string]$Run = "run_latest")
$ErrorActionPreference = "Stop"
$Project = "D:\uegame\amityhorror\amityhorror.uproject"
$Editor = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
$RunDir = Join-Path "D:\uegame\amityhorror\Saved\TricityCaptures\VehicleLab" $Run
$Probes = @(
    @{ Name = "probe_lab_menu";   Map = "/Game/Tricity_UT/Simulation/Tricity_VehicleLab" },
    @{ Name = "probe_amity_menu"; Map = "" }       # empty = project default map (GameDefaultMap, 1stfloorclass)
)
foreach ($pr in $Probes) {
    $out = Join-Path $RunDir $pr.Name
    New-Item -ItemType Directory -Force $out | Out-Null
    $spec = Join-Path $RunDir "spec_$($pr.Name).json"
    @{ label = $pr.Name; out_dir = $out.Replace('\', '/'); warmup_s = 10.0; probe_only = $true; block_physical_input = $true; scenarios = @() } |
        ConvertTo-Json | Out-File -Encoding ascii $spec
    $log = Join-Path $RunDir "game_$($pr.Name).log"
    $args = @("`"$Project`"")
    if ($pr.Map) { $args += $pr.Map }
    $args += @("-game", "-windowed", "-ResX=1600", "-ResY=900", "-TricityDriveTest=$($spec.Replace('\','/'))",
               "-unattended", "-nosplash", "-noxgeshadercompile", "-nosound", "-log", "-abslog=`"$log`"")
    Write-Host "[$($pr.Name)] launching (no -NoAmityStartMenu)"
    $p = Start-Process -FilePath $Editor -ArgumentList $args -PassThru
    $raw = Join-Path $out "raw_results.json"
    $t0 = Get-Date
    while (-not $p.HasExited) {
        Start-Sleep -Seconds 5
        $done = (Test-Path $raw) -and ((Get-Content $raw -Raw) -match '"complete":\s*true')
        if (($done -and ((Get-Date) - $t0).TotalSeconds -gt 20) -or ((Get-Date) - $t0).TotalSeconds -gt 240) {
            Start-Sleep -Seconds 10
            if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; Write-Warning "[$($pr.Name)] stopped PID $($p.Id) (hung or timed out)" }
            break
        }
    }
    if (Test-Path $raw) {
        $e = (Get-Content $raw -Raw | ConvertFrom-Json).environment
        Write-Host ("[{0}] map={1} gm={2} pawn={3} start_menu_subsystem={4} menu_open={5} paused={6}" -f $pr.Name, $e.map, $e.game_mode, $e.pawn, $e.start_menu_subsystem, $e.start_menu_open, $e.world_paused)
    } else { Write-Warning "[$($pr.Name)] no results written" }
}

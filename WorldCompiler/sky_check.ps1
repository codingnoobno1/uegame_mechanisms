# Desktop sky check for Tricity_VehicleLab: 5 fixed cameras (4 horizon headings + zenith-ish) in a real -game session
# (harness views mode, probe_only). Used to confirm the mobile sky dome does not change the desktop look.
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\sky_check.ps1 -Run before
param([string]$Run = "check", [string]$Map = "/Game/Tricity_UT/Simulation/Tricity_VehicleLab")
$ErrorActionPreference = "Stop"
$Project = "D:\uegame\amityhorror\amityhorror.uproject"
$Editor = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
$RunDir = "D:\uegame\amityhorror\Saved\TricityCaptures\MobileSky\$Run"
New-Item -ItemType Directory -Force $RunDir | Out-Null
$z = 300.0
function V($name, $lx, $ly, $lz, $fov) {
    @{ name = $name; loc = @(0.0, 0.0, $z); look_at = @($lx, $ly, $lz); fov = $fov; settle_s = 5.0; measure_s = 2.0 }
}
$views = @(
    (V "horizon_north" 100000 0 8000 75), (V "horizon_east" 0 100000 8000 75),
    (V "horizon_south" -100000 0 8000 75), (V "horizon_west" 0 -100000 8000 75),
    (V "up_45" 70000 20000 70000 90)
)
$spec = @{ label = "sky_$Run"; out_dir = ($RunDir -replace '\\', '/'); warmup_s = 12.0; probe_only = $true;
           block_physical_input = $true; views = $views; scenarios = @() }
$specPath = Join-Path $RunDir "spec.json"
$spec | ConvertTo-Json -Depth 6 | Out-File -Encoding utf8 $specPath
$log = Join-Path $RunDir "game.log"
$args = @("`"$Project`"", $Map, "-game", "-windowed", "-ResX=1600", "-ResY=900", "-NoAmityStartMenu",
          "-TricityDriveTest=$($specPath -replace '\\', '/')", "-unattended", "-nosplash", "-noxgeshadercompile", "-nosound",
          "-log", "-abslog=`"$log`"")
$p = Start-Process -FilePath $Editor -ArgumentList $args -PassThru
$t0 = Get-Date; $raw = Join-Path $RunDir "raw_results.json"; $doneAt = $null
while (-not $p.HasExited) {
    Start-Sleep -Seconds 5
    if (-not $doneAt -and (Test-Path $raw) -and ((Get-Content $raw -Raw) -match '"complete":\s*true')) { $doneAt = Get-Date }
    if (($doneAt -and ((Get-Date) - $doneAt).TotalSeconds -gt 45) -or ((Get-Date) - $t0).TotalSeconds -gt 600) {
        Stop-Process -Id $p.Id -Force; Write-Warning "stopped PID $($p.Id)"; break
    }
}
Write-Host ("[$Run] finished after {0:N0} s; shots in $RunDir\shots" -f ((Get-Date) - $t0).TotalSeconds)

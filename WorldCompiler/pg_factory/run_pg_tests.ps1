# PG_001 in-game verification: hero distance/clay views + 10/50/100 instance scalability (real -game sessions).
#
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\pg_factory\run_pg_tests.ps1 -Run run_01
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\pg_factory\run_pg_tests.ps1 -Run run_01 -Only hero
#
# Each map runs UTricityDriveTestSubsystem in probe-only "views" mode: fixed cameras, 5-6 s settle (streaming,
# LOD, exposure), 3 s measurement (frame/GPU/game/render ms, draw calls, triangles, RAM, VRAM, texture pool),
# screenshot, per-view LOD of every SM_PG* mesh, interior streaming state, actor/component/instance counts.
# Then pg_report.py writes REPORT.md + results.json. Needs the C++ classes compiled (TricityDriveTest views mode).
param(
    [string]$Run = "run_latest",
    [ValidateSet("all", "hero", "scale")][string]$Only = "all",
    [string]$Res = "1600x900"
)
$ErrorActionPreference = "Stop"
$Project = "D:\uegame\amityhorror\amityhorror.uproject"
$Editor = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$RunDir = Join-Path "D:\uegame\amityhorror\Saved\TricityCaptures\PGFactory" $Run
$ResX, $ResY = $Res.Split("x")
python (Join-Path $Here "pg_views.py") $RunDir
if ($LASTEXITCODE -ne 0) { throw "pg_views.py failed" }
$Maps = [ordered]@{
    hero      = "/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGLab"
    scale_010 = "/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGScale_010"
    scale_050 = "/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGScale_050"
    scale_100 = "/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGScale_100"
}
foreach ($k in $Maps.Keys) {
    if ($Only -eq "hero" -and $k -ne "hero") { continue }
    if ($Only -eq "scale" -and $k -eq "hero") { continue }
    $spec = Join-Path $RunDir "spec_$k.json"
    $log = Join-Path $RunDir "game_$k.log"
    Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' or Name='UnrealEditor-Cmd.exe' or Name='amityhorror.exe'" |
        ForEach-Object { "{0} {1}" -f $_.ProcessId, $_.CommandLine } | Out-File -Encoding utf8 (Join-Path $RunDir "concurrent_$k.txt")
    $args = @("`"$Project`"", $Maps[$k], "-game", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-NoAmityStartMenu",
              "-TricityDriveTest=$($spec.Replace('\','/'))", "-unattended", "-nosplash", "-noxgeshadercompile", "-nosound",
              "-log", "-abslog=`"$log`"")
    Write-Host "[$k] launching $($Maps[$k])"
    $t0 = Get-Date
    $p = Start-Process -FilePath $Editor -ArgumentList $args -PassThru
    $raw = Join-Path $RunDir "$k/raw_results.json"
    $doneAt = $null
    while (-not $p.HasExited) {
        Start-Sleep -Seconds 5
        if (-not $doneAt -and (Test-Path $raw) -and ((Get-Content $raw -Raw) -match '"complete":\s*true')) { $doneAt = Get-Date }
        if (($doneAt -and ((Get-Date) - $doneAt).TotalSeconds -gt 45) -or ((Get-Date) - $t0).TotalSeconds -gt 900) {
            Stop-Process -Id $p.Id -Force
            Write-Warning "[$k] stopped PID $($p.Id) ($(if ($doneAt) {'shutdown hang after results'} else {'timeout'}))"
            break
        }
    }
    Write-Host ("[$k] finished after {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds)
}
python (Join-Path $Here "pg_report.py") $RunDir

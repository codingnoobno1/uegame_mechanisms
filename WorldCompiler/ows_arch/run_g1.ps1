# PG_Streaming_V4 Gate G1: compile (portal classes) -> build lab (g1lab batch) -> convert persistent map to WP (RoadLab 128 m grid)
# -> street views + continuous walk test in the editor game (logs: interior states, portal transfers, window captures, streaming source).
param([switch]$SkipCompile, [switch]$SkipBuild)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Lock = "$Here\unreal_lock.ps1"
$Ev = "D:\uegame\amityhorror_build\V4_G1"
$MapDir = "D:\uegame\amityhorror\Content\Tricity_UT\GameplayLabs\Maps"
New-Item -ItemType Directory -Force $Ev | Out-Null
function Locked($purpose, [scriptblock]$body) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose $purpose
    if ($LASTEXITCODE -ne 0) { throw "lock busy" }
    try { & $body } finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
}
if (-not $SkipCompile) {
    Locked "compile editor (portal classes)" {
        & "$Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 | Tee-Object "$Ev\compile.log" | Select-Object -Last 6
        if ($LASTEXITCODE -ne 0) { throw "compile failed - see $Ev\compile.log" }
    }
}
if (-not $SkipBuild) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_batches.ps1" -RunId "g1-$(Get-Date -Format HHmmss)" -Batches "g1lab"
    if ($LASTEXITCODE -ne 0) { throw "g1lab batch failed" }
    Copy-Item "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\batches\g1lab_report.json" "$Ev\g1lab_report.json" -Force
    Get-Content "D:\uegame\amityhorror\Content\Tricity_UT\RoadLab\Maps\Tricity_RoadLab_128m_Src.ini" | Set-Content -Encoding ascii "$MapDir\LV_ExpandedInterior_G1.ini"
    foreach ($p in "$MapDir\LV_ExpandedInterior_G1_WP.umap", "D:\uegame\amityhorror\Content\__ExternalActors__\Tricity_UT\GameplayLabs\Maps\LV_ExpandedInterior_G1_WP") {
        if ((Test-Path $p) -and $p -like "*GameplayLabs*LV_ExpandedInterior_G1_WP*") { Remove-Item $p -Recurse -Force }
    }
    Locked "convert G1 lab to WP" {
        $p = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList @("`"$Proj`"", "/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1",
            "-run=WorldPartitionConvertCommandlet", "-AllowCommandletRendering", "-ConversionSuffix", "-SCCProvider=None", "-unattended", "-nosplash", "-nop4",
            "-noxgeshadercompile", "-abslog=`"$Ev\convert.log`"") -PassThru -Wait -NoNewWindow
        "convert exit $($p.ExitCode)"
        if ($p.ExitCode -ne 0) { throw "convert failed" }
    }
}
$run = "$Ev\run_$(Get-Date -Format HHmmss)"
& $Py "$Here\g1_specs.py" $run
$Map = "/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP"
Locked "G1 views" { & powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_ows_test.ps1" -Map $Map -Spec "$run\spec_views.json" -Label g1_views }
Locked "G1 walk" { & powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_ows_test.ps1" -Map $Map -Spec "$run\spec_walk.json" -Label g1_walk -OnFoot }
"=== log evidence"
Select-String -Path "$run\game_g1_walk.log" -Pattern "\[TricityInterior\]|\[TricityPortal\]" | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' } | Select-Object -First 60
"shots: " + ((Get-ChildItem -Recurse "$run" -Filter *.png | ForEach-Object Name) -join ", ")
"evidence: $run"

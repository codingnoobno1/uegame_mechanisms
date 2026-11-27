# Phase M3.3 + M3.5 — Convert LV_Tricity_82A_Sukhna_Corridor_Src to Hybrid Multi-Grid World Partition
#
# Hybrid Multi-Grid Configuration (M3.3):
#   - TerrainRoadGrid:  252 m cells, 1,008 m loading range, Priority=0
#   - CollisionGrid:    252 m cells,   756 m loading range, Priority=1, bBlockOnSlowStreaming=True
#   - FoliageGrid:      252 m cells,   504 m loading range, Priority=0
#   - BuildingMainGrid: 256 m cells,   768 m loading range, Priority=0 (coordinated with Claude)
#   - LandscapeGridSize=2 (504 m proxies, 1,008 m Macro-Tile alignment preserved)
#   - Uses verified UE 5.3.2 bare `Grids=(...)` LoadConfig syntax & InvariantCulture F6 DebugColor!
param(
    [switch]$SkipLock,
    [string]$Owner = "antigravity-m35-corridor"
)
$ErrorActionPreference = "Stop"
$Inv = [System.Globalization.CultureInfo]::InvariantCulture
$LockScript = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$ContentDir = "D:\uegame\amityhorror\Content"
$MapDir = Join-Path $ContentDir "Tricity_UT\Corridor\Maps"
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\Corridor_M35\logs"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

function Fmt6([double]$v) { return [string]::Format($Inv, "{0:F6}", $v) }

$Grids = @(
    @{ Name = "TerrainRoadGrid";  Cell = 25200; Range = 100800.0; Block = "False"; Prio = 0; R = 0.0; G = 0.85; B = 0.25 },
    @{ Name = "CollisionGrid";    Cell = 25200; Range =  75600.0; Block = "True";  Prio = 1; R = 1.0; G = 0.40; B = 0.00 },
    @{ Name = "FoliageGrid";      Cell = 25200; Range =  50400.0; Block = "False"; Prio = 0; R = 0.2; G = 0.65; B = 0.95 },
    @{ Name = "BuildingMainGrid"; Cell = 25600; Range =  76800.0; Block = "False"; Prio = 0; R = 0.85; G = 0.25; B = 0.85 }
)

$SrcName = "LV_Tricity_82A_Sukhna_Corridor_Src"
$WpName  = "LV_Tricity_82A_Sukhna_Corridor"

$acquired = $false
try {
    if (-not $SkipLock) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action acquire -Owner $Owner -Purpose "M3.3/M3.5 Hybrid Multi-Grid WP Corridor conversion"
        if ($LASTEXITCODE -ne 0) { throw "Could not acquire UNREAL_EXCLUSIVE.lock" }
        $acquired = $true
    }

    function Invoke-UE([string[]]$ProcArgs, [string]$Tag) {
        $p = Start-Process -FilePath $Cmd -ArgumentList $ProcArgs -PassThru -NoNewWindow
        $null = $p.Handle
        if (-not $SkipLock) {
            & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action attach -Owner $Owner -UnrealPid $p.Id | Out-Null
        }
        $p.WaitForExit()
        $p.Refresh()
        if ($p.ExitCode -ne 0) { throw "$Tag failed (exit=$($p.ExitCode))" }
    }

    # Clean stale WP output & clone _Src -> LV_Tricity_82A_Sukhna_Corridor so final map has exact requested name!
    foreach ($p in @(
        (Join-Path $MapDir "$WpName.umap"),
        (Join-Path $ContentDir "__ExternalActors__\Tricity_UT\Corridor\Maps\$WpName"),
        (Join-Path $ContentDir "__ExternalObjects__\Tricity_UT\Corridor\Maps\$WpName")
    )) {
        if (Test-Path $p) { Remove-Item $p -Recurse -Force }
    }
    Copy-Item (Join-Path $MapDir "$SrcName.umap") (Join-Path $MapDir "$WpName.umap") -Force

    $iniPath = Join-Path $MapDir "$WpName.ini"
    if (Test-Path $iniPath) { Remove-Item $iniPath -Force }
    Invoke-UE @(
        "`"$Proj`"", "/Game/Tricity_UT/Corridor/Maps/$WpName",
        "-run=WorldPartitionConvertCommandlet", "-GenerateIni",
        "-AllowCommandletRendering", "-SCCProvider=None", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
        "-abslog=`"$(Join-Path $LogDir 'corridor_genini.log')`""
    ) "Corridor -GenerateIni"

    $tmpl = Get-Content $iniPath
    $lines = @()
    $inHash = $false
    foreach ($l in $tmpl) {
        if ($l -match '^\[') { $inHash = $l -match 'WorldPartitionRuntimeSpatialHash' }
        if ($l -match '^LandscapeGridSize=') { $lines += "LandscapeGridSize=4"; continue }
        if ($l -match '^DataLayerAssetFolder=') { $lines += "DataLayerAssetFolder=/Game/DataLayers/$WpName/"; continue }
        if ($inHash -and $l -match '^[+!-]?Grids=') { continue }
        $lines += $l
        if ($inHash -and $l -match '^\[') {
            foreach ($g in $Grids) {
                $lines += "Grids=(GridName=`"$($g.Name)`",CellSize=$($g.Cell),LoadingRange=$(Fmt6 $g.Range),bBlockOnSlowStreaming=$($g.Block),Origin=(X=0.000000,Y=0.000000),Priority=$($g.Prio),DebugColor=(R=$(Fmt6 $g.R),G=$(Fmt6 $g.G),B=$(Fmt6 $g.B),A=1.000000),bClientOnlyVisible=False,HLODLayer=None)"
            }
        }
    }
    $lines | Set-Content -Encoding ascii $iniPath

    Invoke-UE @(
        "`"$Proj`"", "/Game/Tricity_UT/Corridor/Maps/$WpName",
        "-run=WorldPartitionConvertCommandlet",
        "-AllowCommandletRendering", "-SCCProvider=None", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
        "-abslog=`"$(Join-Path $LogDir 'corridor_convert_wp.log')`""
    ) "Corridor WP Convert"

    # Run MapCheck verification on the converted Hybrid Multi-Grid WP map!
    $env:WP_VERIFY_MAPS = "/Game/Tricity_UT/Corridor/Maps/$WpName"
    $env:WP_VERIFY_REPORT = "D:\uegame\amityhorror\WorldCompiler\design\RoadArchitecture\M3_Delivery\data\m33_corridor_wp_verification_report.json"
    Invoke-UE @(
        "`"$Proj`"",
        "-ExecutePythonScript=`"D:\uegame\amityhorror\WorldCompiler\verify_wp_grids_ue.py`"",
        "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
        "-abslog=`"$(Join-Path $LogDir 'corridor_verify_wp.log')`""
    ) "Corridor WP MapCheck Verify"

    Write-Output "=== CORRIDOR HYBRID MULTI-GRID WP CONVERSION COMPLETE ==="
}
finally {
    if ($acquired) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action release -Owner $Owner | Out-Null
    }
}

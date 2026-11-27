# Convert isolated Tricity RoadLab & M3.0 source maps to UE 5.3.2 World Partition
# multi-grid maps (MainGrid/TerrainRoadGrid + CollisionGrid + optional FoliageGrid)
# using WorldPartitionConvertCommandlet + strict post-conversion verification.
#
# M3.0 Fix 1 & Fix 2:
#   - Uses InvariantCulture F6 formatting for DebugColor & LoadingRange (no more R=100000!)
#   - Supports configurable -LandscapeGridSize (1, 2, 4) for proxy benchmarking
#   - Cleans stale _WP.umap + __ExternalActors__ + __ExternalObjects__ before re-converting
#   - Runs verify_wp_grids_ue.py after conversion to enforce 0 MapCheck grid errors
#     and verify CollisionGrid registration & actor ownership inside UE 5.3.2.
#
# Strictly isolated under /Game/Tricity_UT/RoadLab/Maps — NEVER touches Tricity_Master or OWS maps.
param(
    [switch]$SkipLock,
    [string]$Owner = "antigravity-m30",
    [int]$LandscapeGridSize = 1,
    [string[]]$MapNames = @("Tricity_RoadLab_252m_Src", "Tricity_RoadLab_128m_Src", "Tricity_RoadLab_256m_Src"),
    [switch]$SkipVerify
)

$ErrorActionPreference = "Stop"
$Inv = [System.Globalization.CultureInfo]::InvariantCulture
$LockScript = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$ContentDir = "D:\uegame\amityhorror\Content"
$MapDir = Join-Path $ContentDir "Tricity_UT\RoadLab\Maps"
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\RoadLab_M30\logs"
$VerifyPy = "D:\uegame\amityhorror\WorldCompiler\verify_wp_grids_ue.py"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

function Fmt6([double]$v) {
    return [string]::Format($Inv, "{0:F6}", $v)
}

# Supported RoadLab & M3.0 source map grid specs
$AllVariants = [ordered]@{
    Tricity_RoadLab_252m_Src = @(
        @{ Name = "MainGrid";      Cell = 25200; Range = 75600.0; Block = "False"; Prio = 0; R = 0.0; G = 1.0; B = 0.0 },
        @{ Name = "CollisionGrid"; Cell = 25200; Range = 75600.0; Block = "True";  Prio = 1; R = 1.0; G = 0.4; B = 0.0 }
    )
    Tricity_RoadLab_128m_Src = @(
        @{ Name = "MainGrid";      Cell = 12800; Range = 76800.0; Block = "False"; Prio = 0; R = 0.0; G = 1.0; B = 0.0 },
        @{ Name = "CollisionGrid"; Cell = 12800; Range = 76800.0; Block = "True";  Prio = 1; R = 1.0; G = 0.4; B = 0.0 }
    )
    Tricity_RoadLab_256m_Src = @(
        @{ Name = "MainGrid";      Cell = 25600; Range = 76800.0; Block = "False"; Prio = 0; R = 0.0; G = 1.0; B = 0.0 },
        @{ Name = "CollisionGrid"; Cell = 25600; Range = 76800.0; Block = "True";  Prio = 1; R = 1.0; G = 0.4; B = 0.0 }
    )
    Tricity_RoadLab_252m_M30_LGS1_Src = @(
        @{ Name = "MainGrid";      Cell = 25200; Range = 75600.0; Block = "False"; Prio = 0; R = 0.0; G = 1.0; B = 0.0 },
        @{ Name = "CollisionGrid"; Cell = 25200; Range = 75600.0; Block = "True";  Prio = 1; R = 1.0; G = 0.4; B = 0.0 }
    )
    Tricity_RoadLab_252m_M30_LGS2_Src = @(
        @{ Name = "MainGrid";      Cell = 25200; Range = 75600.0; Block = "False"; Prio = 0; R = 0.0; G = 1.0; B = 0.0 },
        @{ Name = "CollisionGrid"; Cell = 25200; Range = 75600.0; Block = "True";  Prio = 1; R = 1.0; G = 0.4; B = 0.0 }
    )
    Tricity_RoadLab_252m_M30_LGS4_Src = @(
        @{ Name = "MainGrid";      Cell = 25200; Range = 75600.0; Block = "False"; Prio = 0; R = 0.0; G = 1.0; B = 0.0 },
        @{ Name = "CollisionGrid"; Cell = 25200; Range = 75600.0; Block = "True";  Prio = 1; R = 1.0; G = 0.4; B = 0.0 }
    )
    Tricity_RoadLab_Endurance_252m_Src = @(
        @{ Name = "MainGrid";      Cell = 25200; Range = 100800.0; Block = "False"; Prio = 0; R = 0.0; G = 1.0; B = 0.0 },
        @{ Name = "CollisionGrid"; Cell = 25200; Range = 100800.0; Block = "True";  Prio = 1; R = 1.0; G = 0.4; B = 0.0 }
    )
}

function Resolve-Lgs([string]$mapName, [int]$defaultLgs) {
    if ($mapName -match '_LGS(\d+)_') { return [int]$Matches[1] }
    return $defaultLgs
}

$acquired = $false
try {
    if (-not $SkipLock) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action acquire -Owner $Owner -Purpose "RoadLab M3.0 WP conversion (LGS=$LandscapeGridSize)"
        if ($LASTEXITCODE -ne 0) {
            throw "Could not acquire UNREAL_EXCLUSIVE.lock (exit=$LASTEXITCODE)"
        }
        $acquired = $true
    }

    function Invoke-Unreal([string[]]$ProcArgs, [string]$Tag) {
        $t0 = Get-Date
        $p = Start-Process -FilePath $Cmd -ArgumentList $ProcArgs -PassThru -NoNewWindow
        $null = $p.Handle
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action attach -Owner $Owner -UnrealPid $p.Id | Out-Null
        $p.WaitForExit()
        $p.Refresh()
        $sec = ((Get-Date) - $t0).TotalSeconds
        "{0} exit={1} {2:N1}s" -f $Tag, $p.ExitCode, $sec
        if ($p.ExitCode -ne 0) {
            throw "$Tag failed (exit=$($p.ExitCode))"
        }
    }

    function Invoke-Convert([string]$Name, [string[]]$Extra) {
        $tag = ($Extra -join '').Replace('-', '_')
        $log = Join-Path $LogDir "convert_${Name}${tag}.log"
        $convArgs = @(
            "`"$Proj`"",
            "/Game/Tricity_UT/RoadLab/Maps/$Name",
            "-run=WorldPartitionConvertCommandlet",
            "-AllowCommandletRendering",
            "-SCCProvider=None",
            "-unattended",
            "-nosplash",
            "-nop4",
            "-noxgeshadercompile",
            "-abslog=`"$log`""
        ) + $Extra
        Invoke-Unreal $convArgs "${Name} $($Extra -join ' ')"
        Select-String -Path $log -Pattern "CONVERSION COMPLETED|Generated ini|Error:" | Select-Object -Last 6 | ForEach-Object {
            "   " + $_.Line.Substring(0, [Math]::Min(220, $_.Line.Length))
        }
    }

    # 1) Generate clean template INI from first requested source map
    $firstMap = $MapNames[0]
    $tmplIni = Join-Path $MapDir "$firstMap.ini"
    if (Test-Path $tmplIni) { Remove-Item $tmplIni -Force }
    Invoke-Convert $firstMap @("-GenerateIni")
    $tmpl = Get-Content $tmplIni

    # 2) Write properly formatted per-map INI files next to each _Src.umap
    $convertedWpPaths = @()
    foreach ($v in $MapNames) {
        if (-not $AllVariants.Contains($v)) {
            throw "Unknown RoadLab variant '$v'"
        }
        $lgs = Resolve-Lgs $v $LandscapeGridSize
        $lines = @()
        $inHash = $false
        foreach ($l in $tmpl) {
            if ($l -match '^\[') { $inHash = $l -match 'WorldPartitionRuntimeSpatialHash' }
            if ($l -match '^LandscapeGridSize=') {
                $lines += "LandscapeGridSize=$lgs"
                continue
            }
            if ($l -match '^DataLayerAssetFolder=') {
                $lines += "DataLayerAssetFolder=/Game/DataLayers/${v}_WP/"
                continue
            }
            if ($inHash -and $l -match '^[+!-]?Grids=') { continue }
            $lines += $l
            if ($inHash -and $l -match '^\[') {
                # UE 5.3.2 UObject::LoadConfig on standalone LevelConfigFilename reads bare Grids=(...) entries (NOT +Grids=!)
                foreach ($g in $AllVariants[$v]) {
                    $rS = Fmt6 $g.R
                    $gS = Fmt6 $g.G
                    $bS = Fmt6 $g.B
                    $rngS = Fmt6 $g.Range
                    $lines += "Grids=(GridName=`"$($g.Name)`",CellSize=$($g.Cell),LoadingRange=${rngS},bBlockOnSlowStreaming=$($g.Block),Origin=(X=0.000000,Y=0.000000),Priority=$($g.Prio),DebugColor=(R=${rS},G=${gS},B=${bS},A=1.000000),bClientOnlyVisible=False,HLODLayer=None)"
                }
            }
        }
        $iniOut = Join-Path $MapDir "$v.ini"
        $lines | Set-Content -Encoding ascii $iniOut

        # Clean stale _WP outputs & external actor directories so conversion is 100% deterministic
        $wpMap = Join-Path $MapDir "${v}_WP.umap"
        $extAct = Join-Path $ContentDir "__ExternalActors__\Tricity_UT\RoadLab\Maps\${v}_WP"
        $extObj = Join-Path $ContentDir "__ExternalObjects__\Tricity_UT\RoadLab\Maps\${v}_WP"
        foreach ($p in @($wpMap, $extAct, $extObj)) {
            if ((Test-Path $p) -and $p -like "*Tricity_UT\RoadLab\Maps\*_WP*") {
                Remove-Item $p -Recurse -Force
            }
        }
        Invoke-Convert $v @("-ConversionSuffix")
        $convertedWpPaths += "/Game/Tricity_UT/RoadLab/Maps/${v}_WP"
    }

    # 3) Run post-conversion UE 5.3.2 grid verification & MapCheck gate (M3.0 Fix 1)
    if (-not $SkipVerify -and (Test-Path $VerifyPy)) {
        $env:WP_VERIFY_MAPS = ($convertedWpPaths -join ",")
        $vLog = Join-Path $LogDir "verify_wp_grids.log"
        $vArgs = @(
            "`"$Proj`"",
            "-ExecutePythonScript=`"$VerifyPy`"",
            "-unattended",
            "-nosplash",
            "-nop4",
            "-noxgeshadercompile",
            "-abslog=`"$vLog`""
        )
        Invoke-Unreal $vArgs "verify_wp_grids_ue"
    }

    Get-ChildItem $MapDir -Filter "*.umap" | Select-Object Name, Length | Format-Table -AutoSize
}
finally {
    if ($acquired) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action release -Owner $Owner | Out-Null
    }
}

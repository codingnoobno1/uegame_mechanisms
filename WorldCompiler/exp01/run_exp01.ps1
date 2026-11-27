# EXP-01 Phase 1 runner (claude-ows): layout (offline) -> build Src map -> World Partition convert -> editor captures.
#   powershell -NoProfile -ExecutionPolicy Bypass -Command "& 'D:\uegame\amityhorror\WorldCompiler\exp01\run_exp01.ps1' [-ResumeRun <dir>] [-Stages layout,build,convert,capture]"
# Every Unreal stage holds D:\uegame\UNREAL_EXCLUSIVE.lock under a unique token (waits while someone else holds it).
# No keyboard/mouse input is ever sent; captures are SceneCapture2D renders.
param([string]$ResumeRun = "", [string[]]$Stages = @("layout", "build", "convert", "capture"), [int]$WaitMinutes = 240,
      [string]$HarnessLabel = "harness", [string]$HarnessArgs = "--speeds 30,60,100,120 --views --loop --uturn",
      [string]$ResMode = "all", [string]$HarnessExec = "", [string]$Layout = "exp01_layout.json")
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Root = "D:\uegame\amityhorror"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Cmd = "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "$Root\amityhorror.uproject"
$Lock = "$Root\WorldCompiler\ows_arch\unreal_lock.ps1"; $LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
$MapWp = "/Game/Tricity_UT/GameplayLabs/EXP01/LV_EXP01_SectorStreaming"
$MapDir = "$Root\Content\Tricity_UT\GameplayLabs\EXP01"
$Grids = @(
    @{ Name = "TerrainRoadGrid";  Cell = 25200; Range = 100800.0; Block = "False"; Prio = 0 },
    @{ Name = "CollisionGrid";    Cell = 25200; Range =  75600.0; Block = "True";  Prio = 1 },
    @{ Name = "FoliageGrid";      Cell = 25200; Range =  50400.0; Block = "False"; Prio = 0 },
    @{ Name = "BuildingMainGrid"; Cell = 25600; Range =  76800.0; Block = "False"; Prio = 0 })

function Write-Atomic($path, $text) { $tmp = "$path.tmp"; [IO.File]::WriteAllText($tmp, $text, (New-Object Text.UTF8Encoding $false)); Move-Item -Force $tmp $path }
function Save { Write-Atomic "$run\manifest.json" ($M | ConvertTo-Json -Depth 8) }
function Set-Stage($name, $status, $extra = @{}) {
    $s = [ordered]@{ status = $status; utc = (Get-Date).ToUniversalTime().ToString("o") }; foreach ($k in $extra.Keys) { $s[$k] = $extra[$k] }
    $M.stages | Add-Member -NotePropertyName $name -NotePropertyValue ([pscustomobject]$s) -Force; Save
}
function Done($n) { ($M.stages.PSObject.Properties.Name -contains $n) -and $M.stages.$n.status -eq "done" }
function Fail($stage, $msg) { Set-Stage $stage "FAILED" @{ error = $msg }; throw "[$stage] $msg" }
function Locked($stage, [scriptblock]$body) {
    $token = "claude-ows:exp01:{0}:{1}" -f $stage, ([guid]::NewGuid().ToString("N").Substring(0, 8))
    $deadline = (Get-Date).AddMinutes($WaitMinutes)
    while ($true) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $token -Purpose "EXP01 $stage" | Out-Null
        if ($LASTEXITCODE -eq 0) { Start-Sleep -Milliseconds 300; if ((Get-Content $LockFile -Raw | ConvertFrom-Json).owner -eq $token) { break } }
        if ((Get-Date) -gt $deadline) { Fail $stage "Unreal lock busy after $WaitMinutes min" }
        Start-Sleep -Seconds 5
    }
    try { & $body } finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner $token | Out-Null }
}
function Run-UE($stage, [string[]]$ArgList, $logName, $DonePattern = "") {
    $log = "$run\$logName"
    $p = Start-Process -FilePath $Cmd -ArgumentList ($ArgList + @("-abslog=`"$log`"")) -PassThru -NoNewWindow
    $null = $p.Handle; $p.WaitForExit(); $p.Refresh()
    if ($p.ExitCode -ne 0 -and $DonePattern) {
        $done = Select-String -Path $log -Pattern $DonePattern | Select-Object -First 1
        $gpu = Select-String -Path $log -Pattern "TerminateOnGPUCrash|ReportGPUCrash" | Select-Object -First 1
        $early = if ($done) { Select-String -Path $log -Pattern "Assertion failed|Fatal error|LogPython: Error" | Where-Object { $_.LineNumber -lt $done.LineNumber } | Select-Object -First 1 }
        if ($done -and $gpu -and $gpu.LineNumber -gt $done.LineNumber -and -not $early) {
            Write-Warning "[$stage] exit $($p.ExitCode) from a GPU crash after DONE; work was saved, continuing"; return $log
        }
    }
    if ($p.ExitCode -ne 0) { Fail $stage "UnrealEditor-Cmd exit $($p.ExitCode) (see $log)" }
    $fatal = Select-String -Path $log -Pattern "Assertion failed|Fatal error|LogPython: Error" | Select-Object -First 3
    if ($fatal) { Fail $stage ("errors in log: " + (($fatal | ForEach-Object Line) -join " | ")) }
    return $log
}

if ($ResumeRun) { $run = $ResumeRun; $M = Get-Content "$run\manifest.json" -Raw | ConvertFrom-Json }
else {
    $run = "D:\uegame\amityhorror_build\EXP01\run_$(Get-Date -Format yyyyMMdd_HHmmss)"; New-Item -ItemType Directory -Force $run | Out-Null
    $M = [pscustomobject]@{ schema = "exp01-run-v1"; run = $run; created = (Get-Date).ToString("o"); stages = [pscustomobject]@{} }
    Save
}
"EXP01 run: $run"

if ($Stages -contains "layout" -and -not (Done "layout")) {
    & python -I "$Here\exp01_layout.py" | Tee-Object "$run\layout.log" | Select-Object -Last 3
    if ($LASTEXITCODE -ne 0) { Fail "layout" "exp01_layout.py exit $LASTEXITCODE" }
    Set-Stage "layout" "done"
}
if ($Stages -contains "compile" -and -not (Done "compile")) {
    Locked "compile" {
        $busy = Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' or Name='UnrealEditor-Cmd.exe'"
        if ($busy) { Fail "compile" "an Unreal process is running (PID $($busy.ProcessId -join ',')); not compiling over its DLL" }
        foreach ($t in @("amityhorrorEditor", "amityhorror")) {
            & "$Engine\Build\BatchFiles\Build.bat" $t Win64 Development "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 | Tee-Object "$run\compile_$t.log" | Select-Object -Last 4
            if ($LASTEXITCODE -ne 0) { Fail "compile" "$t build exit $LASTEXITCODE" }
        }
    }
    Set-Stage "compile" "done"
}
if ($Stages -contains "import" -and -not (Done "import")) {
    & python -I "$Here\exp01_validate_exchange.py" | Tee-Object "$run\validate.log"
    if ($LASTEXITCODE -ne 0) { Fail "import" "exchange validation rejected assets (see D:\uegame\TricityAssetExchange\rejected)" }
    Locked "import" {
        $log = Run-UE "import" @("`"$Proj`"", "-ExecutePythonScript=`"$Here\exp01_import_ue.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu") "import.log" "\[EXP01Import\] DONE:"
        if (-not (Select-String -Path $log -Pattern "\[EXP01Import\] DONE:" -Quiet)) { Fail "import" "importer did not report DONE (see $log)" }
    }
    Copy-Item "$Here\EXP01_IMPORT_REPORT.json" $run -Force
    Set-Stage "import" "done"
}
if ($Stages -contains "build2" -and -not (Done "build2_$ResMode")) {
    $env:EXP01_RES_MODE = $ResMode
    Locked "build2" {
        $log = Run-UE "build2" @("`"$Proj`"", "-ExecutePythonScript=`"$Here\build_exp01_v2_ue.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu") "build2_$ResMode.log" "\[EXP01\] DONE v2:"
        if (-not (Select-String -Path $log -Pattern "\[EXP01\] DONE v2:" -Quiet)) { Fail "build2_$ResMode" "v2 builder did not report DONE (see $log)" }
    }
    Copy-Item "$Here\EXP01_V2_BUILD_REPORT.json" "$run\EXP01_V2_BUILD_REPORT_$ResMode.json" -Force
    $rep = Get-Content "$Here\EXP01_V2_BUILD_REPORT.json" -Raw | ConvertFrom-Json
    Set-Stage "build2_$ResMode" "done" @{ verify = $rep.verify_ok_fail; warnings = @($rep.warnings).Count }
    foreach ($s in @("bake", "convert", "datalayers", "capture")) { if ($M.stages.PSObject.Properties.Name -contains $s) { $M.stages.PSObject.Properties.Remove($s) } }; Save
}
if ($Stages -contains "bake" -and -not (Done "bake")) {
    Locked "bake" {
        $log = Run-UE "bake" @("`"$Proj`"", "-ExecCmds=`"py D:/uegame/amityhorror/WorldCompiler/exp01/bake_exp01_ue.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu") "bake.log" "\[EXP01Bake\] DONE"
        if (-not (Select-String -Path $log -Pattern "\[EXP01Bake\] DONE" -Quiet)) { Fail "bake" "bake did not report DONE (see $log)" }
    }
    Copy-Item "$Here\EXP01_BAKE_REPORT.json" $run -Force
    Set-Stage "bake" "done"
}
if ($Stages -contains "build" -and -not (Done "build")) {
    Locked "build" {
        $log = Run-UE "build" @("`"$Proj`"", "-ExecutePythonScript=`"$Here\build_exp01_ue.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu") "build_src.log" "\[EXP01\] DONE:"
        if (-not (Select-String -Path $log -Pattern "\[EXP01\] DONE:" -Quiet)) { Fail "build" "builder did not report DONE (see $log)" }
    }
    Copy-Item "$Here\EXP01_PHASE1_BUILD_REPORT.json" $run -Force
    $rep = Get-Content "$Here\EXP01_PHASE1_BUILD_REPORT.json" -Raw | ConvertFrom-Json
    Set-Stage "build" "done" @{ verify = $rep.verify_ok_fail; warnings = @($rep.warnings).Count }
}
if ($Stages -contains "convert" -and -not (Done "convert")) {
    Locked "convert" {
        foreach ($p in @("$MapDir\LV_EXP01_SectorStreaming.umap", "$Root\Content\__ExternalActors__\Tricity_UT\GameplayLabs\EXP01\LV_EXP01_SectorStreaming",
                         "$Root\Content\__ExternalObjects__\Tricity_UT\GameplayLabs\EXP01\LV_EXP01_SectorStreaming", "$MapDir\LV_EXP01_SectorStreaming.ini")) {
            if (Test-Path $p) { Remove-Item $p -Recurse -Force }
        }
        Copy-Item "$MapDir\LV_EXP01_SectorStreaming_Src.umap" "$MapDir\LV_EXP01_SectorStreaming.umap" -Force
        Run-UE "convert" @("`"$Proj`"", $MapWp, "-run=WorldPartitionConvertCommandlet", "-GenerateIni", "-AllowCommandletRendering", "-SCCProvider=None", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile") "convert_genini.log" | Out-Null
        $ini = "$MapDir\LV_EXP01_SectorStreaming.ini"
        if (-not (Test-Path $ini)) { Fail "convert" "GenerateIni produced no $ini" }
        $inv = [Globalization.CultureInfo]::InvariantCulture; $lines = @(); $inHash = $false
        foreach ($l in Get-Content $ini) {
            if ($l -match '^\[') { $inHash = $l -match 'WorldPartitionRuntimeSpatialHash' }
            if ($l -match '^LandscapeGridSize=') { $lines += "LandscapeGridSize=2"; continue }
            if ($inHash -and $l -match '^[+!-]?Grids=') { continue }
            $lines += $l
            if ($inHash -and $l -match '^\[') {
                foreach ($g in $Grids) {
                    $lines += ("Grids=(GridName=`"{0}`",CellSize={1},LoadingRange={2},bBlockOnSlowStreaming={3},Origin=(X=0.000000,Y=0.000000),Priority={4},DebugColor=(R=1.000000,G=1.000000,B=1.000000,A=1.000000),bClientOnlyVisible=False,HLODLayer=None)" -f $g.Name, $g.Cell, $g.Range.ToString("F6", $inv), $g.Block, $g.Prio)
                }
            }
        }
        $lines | Set-Content -Encoding ascii $ini
        Run-UE "convert" @("`"$Proj`"", $MapWp, "-run=WorldPartitionConvertCommandlet", "-AllowCommandletRendering", "-SCCProvider=None", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile") "convert_wp.log" | Out-Null
    }
    $ext = (Get-ChildItem -Recurse -File "$Root\Content\__ExternalActors__\Tricity_UT\GameplayLabs\EXP01\LV_EXP01_SectorStreaming" -ErrorAction SilentlyContinue | Measure-Object).Count
    if ($ext -lt 20) { Fail "convert" "only $ext external actor packages after conversion" }
    Set-Stage "convert" "done" @{ external_actor_packages = $ext }
}
if ($Stages -contains "datalayers" -and -not (Done "datalayers")) {
    Locked "datalayers" {
        $log = Run-UE "datalayers" @("`"$Proj`"", "-ExecutePythonScript=`"$Here\datalayers_exp01_ue.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu") "datalayers.log" "\[EXP01DL\] DONE"
        if (-not (Select-String -Path $log -Pattern "\[EXP01DL\] DONE" -Quiet)) { Fail "datalayers" "data layer step did not report DONE (see $log)" }
    }
    Copy-Item "$Here\EXP01_DATALAYERS_REPORT.json" $run -Force
    Set-Stage "datalayers" "done"
}
if ($Stages -contains "capture" -and -not (Done "capture")) {
    Locked "capture" {
        $log = Run-UE "capture" @("`"$Proj`"", "-ExecCmds=`"py D:/uegame/amityhorror/WorldCompiler/exp01/capture_exp01_ue.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu") "capture.log" "\[EXP01Capture\] DONE"
        if (-not (Select-String -Path $log -Pattern "\[EXP01Capture\] DONE" -Quiet)) { Fail "capture" "capture did not report DONE (see $log)" }
    }
    $pngs = Get-ChildItem "$Root\Saved\TricityCaptures\EXP01\phase1\*.png" -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force "$run\captures" | Out-Null; $pngs | Copy-Item -Destination "$run\captures" -Force
    Set-Stage "capture" "done" @{ views = @($pngs).Count }
}
if ($Stages -contains "harness" -and -not (Done "harness_$HarnessLabel")) {
    $d = "$run\$HarnessLabel"; New-Item -ItemType Directory -Force $d | Out-Null
    $env:EXP01_LAYOUT = $Layout
    & python -I "$Here\exp01_drive_spec.py" $d $HarnessLabel @($HarnessArgs.Split(" ", [StringSplitOptions]::RemoveEmptyEntries)) | Tee-Object "$d\spec_summary.json" | Out-Null
    if ($LASTEXITCODE -ne 0) { Fail "harness_$HarnessLabel" "exp01_drive_spec.py exit $LASTEXITCODE" }
    Locked "harness_$HarnessLabel" {
        $hx = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "$Root\WorldCompiler\ows_arch\run_ows_test.ps1", "-Map", $MapWp, "-Spec", "$d\spec.json", "-Label", $HarnessLabel, "-TimeoutS", "3600")
        if ($HarnessExec) { $hx += @("-Exec", "`"$HarnessExec`"") }
        & powershell @hx
        if ($LASTEXITCODE -ne 0) { Fail "harness_$HarnessLabel" "run_ows_test exit $LASTEXITCODE" }
    }
    & python -I "$Here\exp01_harness_report.py" $d | Tee-Object "$d\report_summary.txt"
    Set-Stage "harness_$HarnessLabel" "done"
}
"EXP01 finished: $run"

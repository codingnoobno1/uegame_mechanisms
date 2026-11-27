# M35 pipeline (claude-ows): plan -> compile -> build Src map -> WP convert -> editor-game route drive -> package -> packaged drive.
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\m35\run_m35.ps1 [-ResumeRun <dir>] [-Stages plan,compile,build,convert,drive,package,packaged_drive]
# Resumable: completed stages in <run>\manifest.json are skipped. Every Unreal/UBT/UAT/Python call checks its exit code; a failed
# stage stops the run and stays recorded. Unreal stages hold D:\uegame\UNREAL_EXCLUSIVE.lock under a unique token.
# Map loading is never nested: each Unreal stage is its own process (UnrealEditor-Cmd -ExecutePythonScript / commandlet).
param([string]$ResumeRun = "", [string[]]$Stages = @("plan", "compile", "build", "convert", "drive", "drive_reverse", "package", "packaged_drive", "packaged_drive_reverse"),
      [int]$WaitMinutes = 240, [int]$Kph = 50)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Root = "D:\uegame\amityhorror"
$Py = "$Root\WorldCompiler\.venv\Scripts\python.exe"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Cmd = "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "$Root\amityhorror.uproject"
$Lock = "$Root\WorldCompiler\ows_arch\unreal_lock.ps1"; $LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
$MapSrc = "/Game/Tricity_UT/Gameplay/LV_Tricity_M35_Playable_Src"
$MapWp = "/Game/Tricity_UT/Gameplay/LV_Tricity_M35_Playable"
$MapDir = "$Root\Content\Tricity_UT\Gameplay"
$PkgOut = "D:\uegame\amityhorror_build\M35_Playable_Win64"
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
    $token = "claude-ows:m35:{0}:{1}" -f $stage, ([guid]::NewGuid().ToString("N").Substring(0, 8))
    $deadline = (Get-Date).AddMinutes($WaitMinutes)
    while ($true) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $token -Purpose "M35 $stage" | Out-Null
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
        # tolerated: a GPU crash (D3D12 page fault / TerminateOnGPUCrash) during editor shutdown AFTER the script reported DONE (map saved)
        $done = Select-String -Path $log -Pattern $DonePattern | Select-Object -First 1
        $gpu = Select-String -Path $log -Pattern "TerminateOnGPUCrash|ReportGPUCrash" | Select-Object -First 1
        $early = if ($done) { Select-String -Path $log -Pattern "Assertion failed|Fatal error|LogPython: Error" | Where-Object { $_.LineNumber -lt $done.LineNumber } | Select-Object -First 1 }
        if ($done -and $gpu -and $gpu.LineNumber -gt $done.LineNumber -and -not $early) {
            Write-Warning "[$stage] UnrealEditor-Cmd exit $($p.ExitCode) from a GPU crash after DONE (line $($done.LineNumber)); work was saved, continuing"
            $script:GpuCrashAfterDone = $true
            return $log
        }
    }
    if ($p.ExitCode -ne 0) { Fail $stage "UnrealEditor-Cmd exit $($p.ExitCode) (see $log)" }
    $fatal = Select-String -Path $log -Pattern "Assertion failed|Fatal error|LogPython: Error" | Select-Object -First 3
    if ($fatal) { Fail $stage ("errors in log: " + (($fatal | ForEach-Object Line) -join " | ")) }
    return $log
}

if ($ResumeRun) { $run = $ResumeRun; $M = Get-Content "$run\manifest.json" -Raw | ConvertFrom-Json }
else {
    $run = "D:\uegame\amityhorror_build\M35\run_$(Get-Date -Format yyyyMMdd_HHmmss)"; New-Item -ItemType Directory -Force $run | Out-Null
    Push-Location $Root; $eap = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    $rev = (& git rev-parse HEAD 2>&1 | Select-Object -First 1).ToString().Trim(); $ErrorActionPreference = $eap; Pop-Location
    $M = [pscustomobject]@{ schema = "m35-run-v1"; run = $run; git_rev = $rev; created = (Get-Date).ToString("o"); stages = [pscustomobject]@{} }
    Save
}
"M35 run: $run"

# ---------------------------------------------------------------- plan (offline)
if ($Stages -contains "plan" -and -not (Done "plan")) {
    & $Py "$Here\m35_plan.py"; if ($LASTEXITCODE -ne 0) { Fail "plan" "m35_plan.py exit $LASTEXITCODE" }
    & $Py "$Here\m35_buildings_obb.py"; if ($LASTEXITCODE -ne 0) { Fail "plan" "m35_buildings_obb.py exit $LASTEXITCODE" }
    $sel = Get-Content "$Here\m35_selection.json" -Raw | ConvertFrom-Json
    if ($sel.coverage.fraction -lt 1.0) { Fail "plan" "route collision coverage $($sel.coverage.fraction) < 1.0" }
    Copy-Item "$Here\m35_selection.json", "$Here\M35_ROUTE_COVERAGE.json" $run -Force
    Set-Stage "plan" "done" @{ counts = $sel.counts; coverage = $sel.coverage.fraction; goal_z = $sel.goal.z_m; start_z = $sel.start.z_m }
}
# ---------------------------------------------------------------- compile editor + Development game (TricityM35 arrival zone)
if ($Stages -contains "compile" -and -not (Done "compile")) {
    Locked "compile" {
        foreach ($t in @(@("amityhorrorEditor", "Development"), @("amityhorror", "Development"))) {
            & "$Engine\Build\BatchFiles\Build.bat" $t[0] Win64 $t[1] "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=4 2>&1 | Tee-Object "$run\compile_$($t[0]).log" | Select-Object -Last 4
            if ($LASTEXITCODE -ne 0) { Fail "compile" "$($t[0]) build exit $LASTEXITCODE" }
        }
    }
    Set-Stage "compile" "done" @{ editor_dll_sha256 = (Get-FileHash -Algorithm SHA256 "$Root\Binaries\Win64\UnrealEditor-amityhorror.dll").Hash.ToLower() }
}
# ---------------------------------------------------------------- build the Src map (one synchronous editor pass)
if ($Stages -contains "build" -and -not (Done "build")) {
    Locked "build" {
        $log = Run-UE "build" @("`"$Proj`"", "-ExecutePythonScript=`"$Here\build_m35_playable_ue.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu") "build_src.log" "\[Corridor_M35\] DONE:"
        if (-not (Select-String -Path $log -Pattern "\[Corridor_M35\] DONE:" -Quiet)) { Fail "build" "builder did not report DONE (see $log)" }
    }
    $rep = Get-Content "$Here\M35_WORLD_BUILD_REPORT.json" -Raw | ConvertFrom-Json
    Copy-Item "$Here\M35_WORLD_BUILD_REPORT.json", "$Here\M35_LOD_REGISTRY.json" $run -Force
    Set-Stage "build" "done" @{ report = $rep }
}
# ---------------------------------------------------------------- World Partition conversion (hybrid multi-grid, in place on a copy)
if ($Stages -contains "convert" -and -not (Done "convert")) {
    Locked "convert" {
        foreach ($p in @("$MapDir\LV_Tricity_M35_Playable.umap", "$Root\Content\__ExternalActors__\Tricity_UT\Gameplay\LV_Tricity_M35_Playable",
                         "$Root\Content\__ExternalObjects__\Tricity_UT\Gameplay\LV_Tricity_M35_Playable", "$MapDir\LV_Tricity_M35_Playable.ini")) {
            if (Test-Path $p) { Remove-Item $p -Recurse -Force }
        }
        Copy-Item "$MapDir\LV_Tricity_M35_Playable_Src.umap" "$MapDir\LV_Tricity_M35_Playable.umap" -Force
        Run-UE "convert" @("`"$Proj`"", $MapWp, "-run=WorldPartitionConvertCommandlet", "-GenerateIni", "-AllowCommandletRendering", "-SCCProvider=None", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile") "convert_genini.log" | Out-Null
        $ini = "$MapDir\LV_Tricity_M35_Playable.ini"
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
    $ext = (Get-ChildItem -Recurse -File "$Root\Content\__ExternalActors__\Tricity_UT\Gameplay\LV_Tricity_M35_Playable" -ErrorAction SilentlyContinue | Measure-Object).Count
    if ($ext -lt 100) { Fail "convert" "only $ext external actor packages after conversion" }
    Set-Stage "convert" "done" @{ external_actor_packages = $ext }
}
# ---------------------------------------------------------------- drive spec (route waypoints -> harness vehicle path)
function Write-DriveSpec($dir, $label, $dirn = "forward") {
    & $Py "$Here\m35_drive_spec.py" "$dir" "$label" "$Kph" "$dirn"; if ($LASTEXITCODE -ne 0) { Fail $label "m35_drive_spec.py exit $LASTEXITCODE" }
}
function Check-Drive($stage, $log, $dirn = "forward") {
    & $Py "$Here\m35_drive_report.py" "$log" "$(Split-Path $log)" "$stage" "$dirn"; if ($LASTEXITCODE -ne 0) { Fail $stage "m35_drive_report.py exit $LASTEXITCODE" }
    $r = Get-Content "$(Split-Path $log)\M35_ROUTE_VALIDATION_$stage.json" -Raw | ConvertFrom-Json
    return $r
}
if ($Stages -contains "drive" -and -not (Done "drive")) {
    $d = "$run\drive_editor"; New-Item -ItemType Directory -Force $d | Out-Null
    Write-DriveSpec $d "m35_drive"
    Locked "drive" {
        & powershell -NoProfile -ExecutionPolicy Bypass -File "$Root\WorldCompiler\ows_arch\run_ows_test.ps1" -Map $MapWp -Spec "$d\spec.json" -Label "m35_drive" -TimeoutS 3000
        if ($LASTEXITCODE -ne 0) { Fail "drive" "run_ows_test exit $LASTEXITCODE" }
    }
    $r = Check-Drive "drive" "$d\game_m35_drive.log"
    Set-Stage "drive" ($(if ($r.verdict -eq "PASSED") { "done" } else { "FAILED" })) @{ verdict = $r.verdict; summary = $r.summary }
    if ($r.verdict -ne "PASSED") { throw "[drive] verdict $($r.verdict)" }
}
if ($Stages -contains "drive_reverse" -and -not (Done "drive_reverse")) {
    # return trip Sukhna Lake -> Amity 82A: same map, spawn chosen by ATricityM35GameMode from -TricityM35Start
    $d = "$run\drive_editor_reverse"; New-Item -ItemType Directory -Force $d | Out-Null
    Write-DriveSpec $d "m35_drive_rev" "reverse"
    Locked "drive_reverse" {
        & powershell -NoProfile -ExecutionPolicy Bypass -File "$Root\WorldCompiler\ows_arch\run_ows_test.ps1" -Map $MapWp -Spec "$d\spec.json" -Label "m35_drive_rev" -TimeoutS 3000 -ExtraArgs "-TricityM35Start=SukhnaLake"
        if ($LASTEXITCODE -ne 0) { Fail "drive_reverse" "run_ows_test exit $LASTEXITCODE" }
    }
    $r = Check-Drive "drive_reverse" "$d\game_m35_drive_rev.log" "reverse"
    Set-Stage "drive_reverse" ($(if ($r.verdict -eq "PASSED") { "done" } else { "FAILED" })) @{ verdict = $r.verdict; summary = $r.summary }
    if ($r.verdict -ne "PASSED") { throw "[drive_reverse] verdict $($r.verdict)" }
}
# ---------------------------------------------------------------- package (Development, only the playable map + dependencies)
if ($Stages -contains "package" -and -not (Done "package")) {
    if (Test-Path $PkgOut) { Rename-Item $PkgOut ("$PkgOut" + "_old_" + (Get-Date -Format yyyyMMdd_HHmmss)) }
    Locked "package" {
        $uat = @("BuildCookRun", "-project=$Proj", "-noP4", "-platform=Win64", "-clientconfig=Development", "-build", "-cook", "-map=$MapWp",
                 "-AdditionalCookerOptions=-noxgeshadercompile", "-stage", "-pak", "-iostore", "-compressed", "-archive", "-archivedirectory=$PkgOut",
                 "-prereqs", "-unattended", "-utf8output")
        & "$Engine\Build\BatchFiles\RunUAT.bat" @uat 2>&1 | Tee-Object "$run\package_buildcookrun.log" | Select-Object -Last 8
        if ($LASTEXITCODE -ne 0) { Fail "package" "BuildCookRun exit $LASTEXITCODE" }
    }
    $game = Get-ChildItem -Recurse -Path $PkgOut -Directory -Filter "amityhorror" | Where-Object { Test-Path "$($_.FullName)\Content" } | Select-Object -First 1
    if (-not $game) { Fail "package" "staged game folder not found in $PkgOut" }
    # loose data files the GPS/minimap read with plain file IO (not in pak): same relative paths as in the project
    $nav = "WorldCompiler\WorldData\Compiled_v3_corridor\corridor_82a_sukhna\corridor_nav_graph_v3.json"
    New-Item -ItemType Directory -Force (Split-Path "$($game.FullName)\$nav") | Out-Null
    Copy-Item "$Root\$nav" "$($game.FullName)\$nav" -Force
    # radar (AmityMinimap) vector data for the corridor maps: loose JSON read with plain file IO
    $radar = "WorldCompiler\WorldData\Compiled\corridor_82a_sukhna_radar"
    New-Item -ItemType Directory -Force "$($game.FullName)\$radar" | Out-Null
    Copy-Item "$Root\$radar\*" "$($game.FullName)\$radar" -Force
    if (Test-Path "$Root\Content\Tricity_UT\UI\MapTiles") { Copy-Item "$Root\Content\Tricity_UT\UI\MapTiles" "$($game.FullName)\Content\Tricity_UT\UI\" -Recurse -Force }
    $root = Split-Path $game.FullName
    "@echo off`r`nstart `"`" `"%~dp0amityhorror.exe`" -TricityStartMap=$MapWp -TricityM35Start=Amity82A" | Set-Content -Encoding ascii "$root\Play_M35_Amity_to_Sukhna.bat"
    "@echo off`r`nstart `"`" `"%~dp0amityhorror.exe`" -TricityStartMap=$MapWp -TricityM35Start=SukhnaLake" | Set-Content -Encoding ascii "$root\Play_M35_Sukhna_to_Amity.bat"
    $size = [math]::Round(((Get-ChildItem -Recurse -File $PkgOut | Measure-Object Length -Sum).Sum) / 1GB, 2)
    Set-Stage "package" "done" @{ out = $PkgOut; launcher = "$root\Play_M35_Amity_to_Sukhna.bat"; size_gb = $size }
}
# ---------------------------------------------------------------- packaged standalone drive (no editor)
function Invoke-PackagedDrive($stage, $dirn, $startTag) {
    $d = "$run\$stage"; New-Item -ItemType Directory -Force $d | Out-Null
    Write-DriveSpec $d "m35_$stage" $dirn
    $exe = Get-ChildItem -Path $PkgOut -Recurse -Filter "amityhorror.exe" | Where-Object { $_.DirectoryName -notmatch "Binaries" } | Select-Object -First 1
    if (-not $exe) { Fail $stage "packaged amityhorror.exe not found" }
    $log = "$d\game_m35_packaged.log"
    Locked $stage {
        $p = Start-Process -FilePath $exe.FullName -ArgumentList @("-TricityStartMap=$MapWp", "-TricityM35Start=$startTag", "-TricityDriveTest=$($d.Replace('\','/'))/spec.json", "-NoAmityStartMenu",
            "-windowed", "-ResX=1920", "-ResY=1080", "-unattended", "-nosound", "-log", "-abslog=`"$log`"", "-ExecCmds=`"r.VSync 0, t.MaxFPS 0`"") -PassThru
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action attach -UnrealPid $p.Id | Out-Null
        $t0 = Get-Date
        while (-not $p.HasExited -and ((Get-Date) - $t0).TotalSeconds -lt 3000) {
            Start-Sleep -Seconds 10
            if ((Test-Path "$d\out\raw_results.json") -and ((Get-Content "$d\out\raw_results.json" -Raw) -match '"complete":\s*true')) { Start-Sleep -Seconds 20; break }
        }
        if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    }
    $r = Check-Drive $stage $log $dirn
    Set-Stage $stage ($(if ($r.verdict -eq "PASSED") { "done" } else { "FAILED" })) @{ verdict = $r.verdict; summary = $r.summary }
    if ($r.verdict -ne "PASSED") { throw "[$stage] verdict $($r.verdict)" }
}
if ($Stages -contains "packaged_drive" -and -not (Done "packaged_drive")) { Invoke-PackagedDrive "packaged_drive" "forward" "Amity82A" }
if ($Stages -contains "packaged_drive_reverse" -and -not (Done "packaged_drive_reverse")) { Invoke-PackagedDrive "packaged_drive_reverse" "reverse" "SukhnaLake" }
"M35 run complete: $run"

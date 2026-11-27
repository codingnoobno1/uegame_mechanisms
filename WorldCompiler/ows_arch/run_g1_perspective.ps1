# Phase 2 perspective validation runner (V4.2, hardened). Stages: prepare -> compile -> pass1 (WIN_001) -> pass2 (four windows)
# -> measure -> validate. Every stage writes its result atomically to <run>\manifest.json; a failed stage stops the run and is kept.
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\ows_arch\run_g1_perspective.ps1 [-ResumeRun <run dir>] [-SkipPass2]
# Guarantees:
#  * $LASTEXITCODE checked after every Unreal / UBT / Python call; stop on first failure.
#  * Provenance: git revision + dirty list, SHA-256 of portal/interior/harness sources, Build.cs, uproject, Config/*.ini, G1 lab
#    assets, and the compiled module DLL. Before each runtime pass the sources/config/assets/DLL must still hash identically to the
#    compile stage (no edits between compilation and validation); otherwise the pass is refused.
#  * Unique Unreal-lock token per stage (owner = claude-ows:<run>:<stage>:<rand>), verified by re-reading the lock after acquire.
#  * Active window count = windows whose EndPlay cleanup reports total_captures > 0 (not merely enabled windows).
#  * PASSED only if the measurement criteria hold; otherwise FAILED / INCONCLUSIVE with reasons.
#  * Never rebuilds or regenerates maps; never edits sources.
param([string]$ResumeRun = "", [int]$WaitMinutes = 360, [switch]$SkipPass2)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Root = "D:\uegame\amityhorror"
$Py = "$Root\WorldCompiler\.venv\Scripts\python.exe"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "$Root\amityhorror.uproject"
$Lock = "$Here\unreal_lock.ps1"
$LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
$Ev = "D:\uegame\amityhorror_build\V4_G1"
$Map = "/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP"
$Ck = "$Root\WorldCompiler\design\PG_Streaming_V4\checkpoint.json"
$Dll = "$Root\Binaries\Win64\UnrealEditor-amityhorror.dll"
$Tracked = @(
    "source\amityhorror\TricityPortal.h", "source\amityhorror\TricityPortal.cpp",
    "source\amityhorror\TricityBuildingInterior.h", "source\amityhorror\TricityBuildingInterior.cpp",
    "source\amityhorror\TricityDriveTest.h", "source\amityhorror\TricityDriveTest.cpp",
    "source\amityhorror\amityhorror.Build.cs", "amityhorror.uproject",
    "Config\DefaultEngine.ini", "Config\DefaultGame.ini", "Config\DefaultInput.ini")
$Assets = @(
    "Content\Tricity_UT\GameplayLabs\Maps\LV_ExpandedInterior_G1_WP.umap",
    "Content\Tricity_UT\GameplayLabs\G1\L_INT_EXP_PG_001.umap",
    "Content\Tricity_UT\GameplayLabs\G1\SM_EXP_PG_001_Exterior.uasset",
    "Content\Tricity_UT\GameplayLabs\G1\SM_EXP_PG_001_WindowWall.uasset",
    "Content\Tricity_UT\GameplayLabs\Materials\M_TricityPortal.uasset")

function Write-Atomic($path, $text) { $tmp = "$path.tmp"; [IO.File]::WriteAllText($tmp, $text, (New-Object Text.UTF8Encoding $false)); Move-Item -Force $tmp $path }
function Save-Manifest { Write-Atomic "$run\manifest.json" ($M | ConvertTo-Json -Depth 8) }
function Set-Stage($name, $status, $extra = @{}) {
    $s = [ordered]@{ status = $status; utc = (Get-Date).ToUniversalTime().ToString("o") }
    foreach ($k in $extra.Keys) { $s[$k] = $extra[$k] }
    $M.stages | Add-Member -NotePropertyName $name -NotePropertyValue ([pscustomobject]$s) -Force
    Save-Manifest
    Write-Atomic $Ck (([ordered]@{ updated_utc = $s.utc; runner = "run_g1_perspective.ps1"; run = $run; stage = $name; status = $status }) | ConvertTo-Json)
}
function Stage-Done($name) { return ($M.stages.PSObject.Properties.Name -contains $name) -and ($M.stages.$name.status -eq "done") }
function Fail($stage, $msg) { Set-Stage $stage "FAILED" @{ error = $msg }; throw "[$stage] $msg" }
function Hash-Set($paths) {
    $h = [ordered]@{}
    foreach ($p in $paths) { $f = Join-Path $Root $p; $h[$p] = if (Test-Path $f) { (Get-FileHash -Algorithm SHA256 $f).Hash.ToLower() } else { "MISSING" } }
    return $h
}
function Compare-Hashes($a, $b) {
    $diff = @()
    foreach ($k in $a.PSObject.Properties.Name) { if ($a.$k -ne $b[$k]) { $diff += $k } }
    return $diff
}
function Locked($stage, $purpose, [scriptblock]$body) {
    $token = "claude-ows:{0}:{1}:{2}" -f (Split-Path $run -Leaf), $stage, ([guid]::NewGuid().ToString("N").Substring(0, 8))
    $deadline = (Get-Date).AddMinutes($WaitMinutes)
    while ($true) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $token -Purpose $purpose | Out-Null
        if ($LASTEXITCODE -eq 0) {
            Start-Sleep -Milliseconds 300
            $l = Get-Content $LockFile -Raw | ConvertFrom-Json
            if ($l.owner -eq $token) { break }          # lost a race: someone else wrote the lock right after us
        }
        if ((Get-Date) -gt $deadline) { Fail $stage "Unreal lock still busy after $WaitMinutes min" }
        "$(Get-Date -Format HH:mm:ss) lock busy - waiting ($purpose)"
        Start-Sleep -Seconds 60
    }
    try { & $body } finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner $token | Out-Null }
}
function Assert-Frozen($stage) {
    # sources, config and lab assets must be exactly what was compiled; the DLL must be the compiled one
    $d = @(Compare-Hashes $M.compile.source_hashes (Hash-Set $Tracked)) + @(Compare-Hashes $M.compile.asset_hashes (Hash-Set $Assets))
    if ($d.Count) { Fail $stage ("changed since compile: " + ($d -join ", ")) }
    if ((Get-FileHash -Algorithm SHA256 $Dll).Hash.ToLower() -ne $M.compile.dll_sha256) { Fail $stage "module DLL changed since compile" }
}

# ------------------------------------------------------------------ run directory / manifest (resume or new)
if ($ResumeRun) {
    $run = $ResumeRun
    if (-not (Test-Path "$run\manifest.json")) { throw "no manifest in $run" }
    $M = Get-Content "$run\manifest.json" -Raw | ConvertFrom-Json
    "resuming $run (done: $(($M.stages.PSObject.Properties | Where-Object { $_.Value.status -eq 'done' } | ForEach-Object Name) -join ', '))"
} else {
    $run = "$Ev\run_persp_$(Get-Date -Format yyyyMMdd_HHmmss)"
    New-Item -ItemType Directory -Force $run | Out-Null
    $M = [pscustomobject]@{ schema = "g1-perspective-run-v1"; run = $run; created_utc = (Get-Date).ToUniversalTime().ToString("o"); stages = [pscustomobject]@{} }
}

# ------------------------------------------------------------------ prepare: provenance + frozen source copy + specs
if (-not (Stage-Done "prepare")) {
    Push-Location $Root
    $eap = $ErrorActionPreference; $ErrorActionPreference = "Continue"      # git may print CRLF warnings on stderr
    $rev = (& git rev-parse HEAD 2>&1 | Select-Object -First 1).ToString().Trim()
    $dirty = @(& git status --porcelain 2>&1 | ForEach-Object { $_.ToString() } | Where-Object { $_ -notmatch "^warning:" })
    $ErrorActionPreference = $eap
    Pop-Location
    if ($rev -notmatch "^[0-9a-f]{40}$") { Fail "prepare" "git revision unavailable: $rev" }
    & $Py "$Here\g1_specs.py" $run
    if ($LASTEXITCODE -ne 0) { Fail "prepare" "g1_specs.py exit $LASTEXITCODE" }
    New-Item -ItemType Directory -Force "$run\frozen_src" | Out-Null
    foreach ($p in $Tracked) { if (Test-Path "$Root\$p") { Copy-Item "$Root\$p" "$run\frozen_src\" -Force } }
    $M | Add-Member -NotePropertyName provenance -NotePropertyValue ([pscustomobject]@{
        git_rev = $rev; git_dirty = $dirty; source_hashes = (Hash-Set $Tracked); asset_hashes = (Hash-Set $Assets) }) -Force
    Set-Stage "prepare" "done"
}

# ------------------------------------------------------------------ compile (skipped when the DLL is already newer than every tracked source)
if (-not (Stage-Done "compile")) {
    $newest = ($Tracked | ForEach-Object { Join-Path $Root $_ } | Where-Object { Test-Path $_ } | Get-Item | Measure-Object LastWriteTime -Maximum).Maximum
    $before = Hash-Set $Tracked
    if (-not (Test-Path $Dll) -or $newest -gt (Get-Item $Dll).LastWriteTime) {
        Set-Stage "compile" "waiting_for_lock"
        Locked "compile" "G1 perspective: compile portal test hooks" {
            & "$Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 | Tee-Object "$run\compile.log" | Select-Object -Last 6
            if ($LASTEXITCODE -ne 0) { Fail "compile" "Build.bat exit $LASTEXITCODE (see $run\compile.log)" }
        }
    } else { "compile: DLL newer than all tracked sources - reusing it" }
    $after = Hash-Set $Tracked
    $d = @(Compare-Hashes ([pscustomobject]$before) $after)
    if ($d.Count) { Fail "compile" ("sources changed during compile: " + ($d -join ", ")) }
    if ((Get-Item $Dll).LastWriteTime -lt $newest) { Fail "compile" "DLL older than sources after compile" }
    $M | Add-Member -NotePropertyName compile -NotePropertyValue ([pscustomobject]@{
        source_hashes = [pscustomobject]$after; asset_hashes = [pscustomobject](Hash-Set $Assets)
        dll_sha256 = (Get-FileHash -Algorithm SHA256 $Dll).Hash.ToLower(); dll_mtime = (Get-Item $Dll).LastWriteTime.ToString("o") }) -Force
    Set-Stage "compile" "done"
}

# ------------------------------------------------------------------ runtime passes
$prog = (Get-Content "$run\spec_walk_v4.json" -Raw | ConvertFrom-Json).cam_program
foreach ($pass in 1, 2) {
    $stage = "pass$pass"
    if ($pass -eq 2 -and $SkipPass2) { continue }
    if (Stage-Done $stage) { continue }
    $sub = if ($pass -eq 1) { "$run\pass1" } else { "$run\pass2_four_windows" }
    if (Test-Path $sub) { Remove-Item -Recurse -Force $sub }        # a failed/partial earlier attempt is never reused
    New-Item -ItemType Directory -Force $sub | Out-Null
    $spec = Get-Content "$run\spec_walk_v4.json" -Raw | ConvertFrom-Json
    $spec.label = "g1_walk_v4_p$pass"; $spec.out_dir = ($sub + "\walk_v4").Replace('\', '/')
    Write-Atomic "$sub\spec.json" ($spec | ConvertTo-Json -Depth 10)
    $diag = "$sub\diag".Replace('\', '/')
    $extra = "-TricityPortalDiag=$diag -TricityPortalFirstPerson -TricityPortalDepthMarkers -TricityPortalCamProgram=$prog"
    $exec = if ($pass -eq 2) { "tricity.Portal.EnableBenchmarkWindows 1" } else { "" }
    Set-Stage $stage "waiting_for_lock"
    Locked $stage "G1 perspective pass $pass" {
        Assert-Frozen $stage
        Set-Stage $stage "running"
        # an empty -Exec "" arrives as a missing argument through powershell -File: only pass it when set
        $targs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "$Here\run_ows_test.ps1", "-Map", $Map, "-Spec", "$sub\spec.json",
                   "-Label", "p$pass", "-OnFoot", "-ExtraArgs", $extra)
        if ($exec) { $targs += @("-Exec", $exec) }
        & powershell @targs
        if ($LASTEXITCODE -ne 0) { Fail $stage "run_ows_test exit $LASTEXITCODE" }
    }
    $log = "$sub\game_p$pass.log"
    if (-not (Test-Path $log)) { Fail $stage "game log missing" }
    $L = Get-Content $log
    $bad = $L | Select-String -Pattern "Fatal error|Failed to load .*Tricity|Unknown property|LoadErrors: .*Tricity" | Select-Object -First 3
    if ($bad) { Fail $stage ("asset/class mismatch in log: " + (($bad | ForEach-Object Line) -join " | ")) }
    if (-not ($L -match "\[TricityPortalTest\] enabled: firstPerson=1 markers=1 programSteps=11")) { Fail $stage "test hooks not active (wrong binary?)" }
    $steps = @($L | Select-String -Pattern "\[TricityPortalTest\] step (\S+) applied .*\((\d+) active windows\)" | ForEach-Object { [pscustomobject]@{ tag = $_.Matches[0].Groups[1].Value; active = [int]$_.Matches[0].Groups[2].Value } })
    $caps = @($L | Select-String -Pattern "window (WIN_\d+) cleanup complete \(reason=EndPlay, total_captures=(\d+)\)" | ForEach-Object { [pscustomobject]@{ window = $_.Matches[0].Groups[1].Value; captures = [int]$_.Matches[0].Groups[2].Value } })
    $activeWindows = @($caps | Where-Object { $_.captures -gt 0 } | ForEach-Object window)
    $roundTrip = [ordered]@{
        entered = [bool]($L -match "ENT_EXT -> EXP_PG_001/ENT_INT: pawn .* moved"); returned = [bool]($L -match "ENT_INT -> EXP_PG_001/ENT_EXT: pawn .* moved")
        unloaded = [bool]($L -match "Unloading -> Unloaded"); retention_released = [bool]($L -match "exterior streaming source EXP_PG_001 disabled \(0 requests") }
    & $Py "$Here\measure_portal_perspective.py" $sub
    if ($LASTEXITCODE -ne 0) { Fail $stage "measure_portal_perspective.py exit $LASTEXITCODE" }
    Set-Stage $stage "done" @{ dir = $sub; program_steps_applied = $steps.Count; max_active_windows_at_steps = (($steps | Measure-Object active -Maximum).Maximum)
        windows_with_captures = $activeWindows; captures = $caps; round_trip = $roundTrip }
}

# ------------------------------------------------------------------ validate (PASSED only when the numbers support it)
$reasons = @(); $summary = [ordered]@{}
foreach ($pass in 1, 2) {
    $stage = "pass$pass"
    if (-not (Stage-Done $stage)) { continue }
    $S = $M.stages.$stage
    $rep = Get-Content (Join-Path $S.dir "diag\perspective_report.json") -Raw | ConvertFrom-Json
    $stepDumps = @($rep | Where-Object { $_.dump -match "^portal_rt_WIN_001_step" })
    $close = @($stepDumps | Where-Object { $_.cam_local[0] -gt -500 })        # within 5 m of the interior window
    $measured = @($close | Where-Object { $_.markers_detected -ge 3 })
    $maxErr = ($measured | Measure-Object max_abs_error_px -Maximum).Maximum
    $summary[$stage] = [ordered]@{ step_dumps = $stepDumps.Count; close_dumps = $close.Count; close_dumps_with_3plus_markers = $measured.Count
        max_abs_marker_error_px = $maxErr; windows_with_captures = $S.windows_with_captures; round_trip = $S.round_trip }
    if ($S.program_steps_applied -lt 11) { $reasons += "${stage}: only $($S.program_steps_applied)/11 program steps applied" }
    if ($stepDumps.Count -lt 9) { $reasons += "${stage}: only $($stepDumps.Count) WIN_001 step dumps" }
    if ($measured.Count -lt 3) { $reasons += "${stage}: <3 close-range dumps with >=3 markers detected" }
    elseif ($maxErr -gt 4.0) { $reasons += "${stage}: marker reprojection error $maxErr px > 4 px" }
    foreach ($k in "entered", "returned", "unloaded", "retention_released") { if (-not $S.round_trip.$k) { $reasons += "${stage}: round trip '$k' not observed" } }
    if ($pass -eq 2 -and @($S.windows_with_captures).Count -lt 2) { $reasons += "pass2: only $(@($S.windows_with_captures).Count) window(s) actually captured" }
}
$verdict = if ($reasons.Count -eq 0 -and $summary.Count -gt 0) { "PASSED" } elseif ($summary.Count -eq 0) { "INCONCLUSIVE" } else { "FAILED" }
Set-Stage "validate" $verdict @{ summary = $summary; reasons = $reasons }
"verdict: $verdict"
$reasons | ForEach-Object { "  - $_" }
($summary | ConvertTo-Json -Depth 6)
"evidence: $run"

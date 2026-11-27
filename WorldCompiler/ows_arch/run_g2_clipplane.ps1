# G2 Phase 3: r.AllowGlobalClipPlane A/B without touching the shared Config/DefaultEngine.ini.
#   A = project setting (True): global clip plane + exact player projection (canonical portal path)
#   B = per-process override False: shell exclusion + near-plane projection fallback
# Per config: RoadLab 252 m views (outdoor, project-wide base-pass cost) warm-up + measured, then the G1 6-stage benchmark
# (Antigravity's spec generator g1_hardened_specs.py, reused unchanged). The effective cvar value is verified from each game log.
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\ows_arch\run_g2_clipplane.ps1 [-ResumeRun <dir>] [-Configs A,B]
param([string]$ResumeRun = "", [string[]]$Configs = @("A", "B"), [int]$WaitMinutes = 360)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Lock = "$Here\unreal_lock.ps1"; $LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
$Ev = "D:\uegame\amityhorror_build\V4_G2"
$Dll = "D:\uegame\amityhorror\Binaries\Win64\UnrealEditor-amityhorror.dll"
$RoadMap = "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_Src_WP"
$G1Map = "/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP"
$RoadSpec = "D:\uegame\amityhorror\Saved\TricityCaptures\RoadLab_M2\SuiteA_Views_LOD_252m\spec.json"
$Override = @{ A = ""; B = "-ini:Engine:[/Script/Engine.RendererSettings]:r.AllowGlobalClipPlane=False" }
$Expect = @{ A = "1"; B = "0" }

function Write-Atomic($path, $text) { $tmp = "$path.tmp"; [IO.File]::WriteAllText($tmp, $text, (New-Object Text.UTF8Encoding $false)); Move-Item -Force $tmp $path }
function Save { Write-Atomic "$run\manifest.json" ($M | ConvertTo-Json -Depth 8) }
function Set-Stage($name, $status, $extra = @{}) {
    $s = [ordered]@{ status = $status; utc = (Get-Date).ToUniversalTime().ToString("o") }; foreach ($k in $extra.Keys) { $s[$k] = $extra[$k] }
    $M.stages | Add-Member -NotePropertyName $name -NotePropertyValue ([pscustomobject]$s) -Force; Save
}
function Done($name) { ($M.stages.PSObject.Properties.Name -contains $name) -and $M.stages.$name.status -eq "done" }
function Fail($stage, $msg) { Set-Stage $stage "FAILED" @{ error = $msg }; throw "[$stage] $msg" }
function Locked($stage, [scriptblock]$body) {
    $token = "claude-ows:g2:{0}:{1}" -f $stage, ([guid]::NewGuid().ToString("N").Substring(0, 8))
    $deadline = (Get-Date).AddMinutes($WaitMinutes)
    while ($true) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $token -Purpose "G2 clip-plane A/B $stage" | Out-Null
        if ($LASTEXITCODE -eq 0) { Start-Sleep -Milliseconds 300; if ((Get-Content $LockFile -Raw | ConvertFrom-Json).owner -eq $token) { break } }
        if ((Get-Date) -gt $deadline) { Fail $stage "lock busy after $WaitMinutes min" }
        "$(Get-Date -Format HH:mm:ss) lock busy - waiting ($stage)"; Start-Sleep -Seconds 60
    }
    try { & $body } finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner $token | Out-Null }
}
function Run-Game($stage, $map, $spec, $label, $cfg, [switch]$OnFoot) {
    if (Done $stage) { return }
    Set-Stage $stage "waiting_for_lock"
    Locked $stage {
        if ((Get-FileHash -Algorithm SHA256 $Dll).Hash.ToLower() -ne $M.dll_sha256) { Fail $stage "module DLL changed since this run started" }
        $a = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "$Here\run_ows_test.ps1", "-Map", $map, "-Spec", $spec, "-Label", $label,
               "-Exec", "r.AllowGlobalClipPlane")                     # prints the effective value into the log
        if ($Override[$cfg]) { $a += @("-ExtraArgs", $Override[$cfg]) }
        if ($OnFoot) { $a += "-OnFoot" }
        & powershell @a
        if ($LASTEXITCODE -ne 0) { Fail $stage "run_ows_test exit $LASTEXITCODE" }
    }
    $log = Join-Path (Split-Path $spec) "game_$label.log"
    $m = Select-String -Path $log -Pattern 'r\.AllowGlobalClipPlane = "(\d)"' | Select-Object -First 1
    $val = if ($m) { $m.Matches[0].Groups[1].Value } else { "unknown" }
    if ($val -ne $Expect[$cfg]) { Fail $stage "effective r.AllowGlobalClipPlane=$val, expected $($Expect[$cfg]) for config $cfg" }
    Set-Stage $stage "done" @{ log = $log; clip_plane = $val }
}

if ($ResumeRun) { $run = $ResumeRun; $M = Get-Content "$run\manifest.json" -Raw | ConvertFrom-Json }
else {
    $run = "$Ev\run_clip_$(Get-Date -Format yyyyMMdd_HHmmss)"; New-Item -ItemType Directory -Force $run | Out-Null
    $M = [pscustomobject]@{ schema = "g2-clipplane-ab-v1"; run = $run; dll_sha256 = (Get-FileHash -Algorithm SHA256 $Dll).Hash.ToLower()
        config_sha256 = (Get-FileHash -Algorithm SHA256 "D:\uegame\amityhorror\Config\DefaultEngine.ini").Hash.ToLower(); stages = [pscustomobject]@{} }
    Save
}
foreach ($cfg in $Configs) {
    $d = "$run\$cfg"; New-Item -ItemType Directory -Force "$d\road_warm", "$d\road", "$d\g1" | Out-Null
    foreach ($r in "road_warm", "road") {
        $s = Get-Content $RoadSpec -Raw | ConvertFrom-Json
        $s.label = "${cfg}_$r"; $s.out_dir = "$d\$r"
        Write-Atomic "$d\$r\spec.json" ($s | ConvertTo-Json -Depth 10)
        Run-Game "${cfg}_$r" $RoadMap "$d\$r\spec.json" "${cfg}_$r" $cfg
    }
    if (-not (Test-Path "$d\g1\spec_benchmark_6stage.json")) {
        & $Py "$Here\g1_hardened_specs.py" "$d\g1"
        if ($LASTEXITCODE -ne 0) { Fail "${cfg}_g1_specs" "g1_hardened_specs.py exit $LASTEXITCODE" }
    }
    Run-Game "${cfg}_g1_bench" $G1Map "$d\g1\spec_benchmark_6stage.json" "${cfg}_g1_bench" $cfg -OnFoot
}
Set-Stage "collect" "running"
& $Py "$Here\summarize_g2_clipplane.py" $run
if ($LASTEXITCODE -ne 0) { Fail "collect" "summarize_g2_clipplane.py exit $LASTEXITCODE" }
Set-Stage "collect" "done"
"evidence: $run"

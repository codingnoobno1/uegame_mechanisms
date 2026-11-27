# Phase 3A verification chain under the shared Unreal lock (one -game session at a time).
param([string]$Run = "verify_01", [string[]]$Steps = @("lodlab", "street", "pilot"))
$ErrorActionPreference = "Stop"
$Steps = @(($Steps -join ",").Split(",") | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Lock = Join-Path $Here "unreal_lock.ps1"
$Test = Join-Path $Here "run_ows_test.ps1"
$Root = "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\$Run"
$Maps = "/Game/Tricity_UT/OWS_Phase3A/Maps"
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "verification $Run"
if ($LASTEXITCODE -ne 0) { throw "Unreal lock busy" }
function Invoke-Test($map, $spec, $label, $extra) {
    $args = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $Test, "-Map", $map, "-Spec", $spec, "-Label", $label) + $extra
    & powershell @args
    if ($LASTEXITCODE -ne 0) { throw "[$label] produced no fresh results (exit $LASTEXITCODE); verification chain stopped" }
}
try {
    if ($Steps -contains "lodlab") {
        foreach ($lod in 0..3) {
            $d = Join-Path $Root "lodlab_force$lod"
            & $Py (Join-Path $Here "ows_lodlab_views.py") $d | Out-Host
            Invoke-Test "$Maps/OWS_LODLab" (Join-Path $d "spec_views.json") "lodlab_force$lod" @("-Exec", "r.ForceLOD $lod")
        }
    }
    if ($Steps -contains "street" -or $Steps -contains "pilot" -or $Steps -contains "pilot_views" -or $Steps -contains "drive") {
        $d = Join-Path $Root "specs"
        if (Test-Path (Join-Path $d "spec_drive.json")) {
            "reusing specs in $d (results already captured against them stay valid)" | Out-Host
        } else {
        & $Py (Join-Path $Here "ows_tests.py") $d | Out-Host
        & $Py -c "import json,sys; d=sys.argv[1]; s=json.load(open(d+'/spec_views.json')); keep=[v for v in s['views'] if v['name'].startswith(('refstreet','interior'))]; json.dump(dict(s,views=keep,out_dir=s['out_dir']+'/street'),open(d+'/spec_street.json','w'),indent=1); rest=[v for v in s['views'] if not v['name'].startswith(('refstreet','interior','construction'))]; json.dump(dict(s,views=rest,out_dir=s['out_dir']+'/pilot_views'),open(d+'/spec_pilot_views.json','w'),indent=1); print(len(keep),'street views',len(rest),'pilot views')" $d | Out-Host
        }
    }
    if ($Steps -contains "street") {
        Invoke-Test "$Maps/OWS_RefStreet" (Join-Path $Root "specs\spec_street.json") "street_views" @()
        Invoke-Test "$Maps/OWS_RefStreet" (Join-Path $Root "specs\spec_walk.json") "street_walk" @("-OnFoot")
    }
    if ($Steps -contains "pilot" -or $Steps -contains "pilot_views") {
        Invoke-Test "$Maps/OWS_PilotSouth_Src" (Join-Path $Root "specs\spec_pilot_views.json") "pilot_views" @()
    }
    if ($Steps -contains "pilot" -or $Steps -contains "drive") {
        Invoke-Test "$Maps/OWS_PilotSouth_Src" (Join-Path $Root "specs\spec_drive.json") "pilot_drive" @("-Trace")
    }
} finally {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows"
}

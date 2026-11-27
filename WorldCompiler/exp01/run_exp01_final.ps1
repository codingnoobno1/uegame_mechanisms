# EXP-01 final chain: full residential propagation -> bake -> WP -> data layers -> hybrid drives/views -> mode comparisons.
param([string]$ResumeRun = "")
$ErrorActionPreference = "Stop"
$S = "D:\uegame\amityhorror\WorldCompiler\exp01\run_exp01.ps1"
$env:EXP01_IMPORT_TEXTURES = "0"; $env:EXP01_ALLOW_REIMPORT = "1"
function Step([string]$label, [string]$stages, [string]$extra) {
    $cmd = "& '$S' $(if ($script:Run) { "-ResumeRun '$script:Run'" }) -Stages $stages -Layout exp01_layout_v2.json $extra"
    "=== $label : $cmd"
    $out = powershell -NoProfile -ExecutionPolicy Bypass -Command $cmd
    $out | Select-Object -Last 14
    if (-not $script:Run) { $script:Run = (($out | Where-Object { $_ -match '^EXP01 run: ' } | Select-Object -First 1) -replace '^EXP01 run: ', '').Trim() }
    if ($LASTEXITCODE -ne 0) { throw "$label failed" }
}
$script:Run = $ResumeRun
Step "build all" "build2,bake,convert,datalayers" "-ResMode all"
Step "hybrid drives" "harness" "-HarnessLabel final_drive -HarnessArgs '--speeds 30,60,100,120 --loop --uturn'"
Step "hybrid views" "harness" "-HarnessLabel final_views -HarnessArgs '--views'"
foreach ($m in 1, 2, 3) {
    Step "mode $m views" "harness" "-HarnessLabel mode${m}_views -HarnessArgs '--views' -HarnessExec 'TricitySector.Mode $m'"
    Step "mode $m drive" "harness" "-HarnessLabel mode${m}_pass -HarnessArgs '--speeds 100' -HarnessExec 'TricitySector.Mode $m'"
}
"FINAL CHAIN DONE: $script:Run"

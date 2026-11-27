# Phase 1 patch installation test (approved 2026-11-26): an interior-only change (PG interior lighting package v2) released as a patch
# against Shipping release B1, installed onto a COPY of the untouched B1 install, then run and compared with B1.
#   1 rebuild the PG interior level with furniture v2 + lighting v2 (interior only)
#   2 Shipping pipeline: cook -> canonicalize -> stage with -generatepatch -basedonreleaseversion=B1 (IoStore, as the release)
#   3 install: Installed\B1_pristine (never modified) -> copy to Installed\B1_plus_P2, add only the patch containers
#   4 verify: pristine unchanged (snapshot), patched install runs; interior views B1 vs B1+P2
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Bid = "ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7"
$Reg = "D:\uegame\amityhorror\WorldCompiler\design\EvolvableOpenWorld\registry"
$I = "D:\uegame\amityhorror_build\Installed"
$Ev = "D:\uegame\amityhorror_build\ShippingEvidence\P2"
$Maps = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism+/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab+/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_Lab"
New-Item -ItemType Directory -Force $Ev | Out-Null
"=== 1 interior-only change: lighting v2 (furniture v2 kept)"
& powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_batches.ps1" -RunId "eow-p2-light-$(Get-Date -Format HHmmss)" `
    -Batches "interior_levels:ONLY_ID=$Bid;FURNITURE_PKG=$Reg\furniture\${Bid}_v2.json;INT_LIGHT=$Reg\lighting\${Bid}_v2.json"
if ($LASTEXITCODE -ne 0) { throw "interior level rebuild failed" }
"=== 2 patch build against B1"
& powershell -NoProfile -ExecutionPolicy Bypass -File "D:\uegame\amityhorror\WorldCompiler\build_windows_sukhna_shipping.ps1" -Tag P2 -Steps cook,canonicalize,stage,post `
    -BasedOnRelease B1 -Out D:\uegame\amityhorror_build\ShippingPipeline\P2 -Maps $Maps
if ($LASTEXITCODE -ne 0) { throw "patch build failed" }
& $Py "$Here\release_tools.py" diff "D:\uegame\amityhorror_build\ShippingEvidence\B1\cooked_snapshot.json" "$Ev\cooked_snapshot.json" "$Ev\diff_cooked_vs_B1.json"
$paks = "D:\uegame\amityhorror_build\ShippingPipeline\P2\Windows\amityhorror\Content\Paks"
Get-ChildItem $paks | Select-Object Name, Length | Format-Table -AutoSize | Out-String | Tee-Object "$Ev\p2_paks_listing.txt"
$patch = @(Get-ChildItem $paks | Where-Object { $_.Name -match '_P\.(pak|utoc|ucas|sig)$' })
if (-not $patch) { throw "no *_P patch containers produced - see $Ev\03_stage_package.log" }
"=== 3 install onto a copy of the untouched B1"
& $Py "$Here\release_tools.py" snapshot "$I\B1_pristine" "$Ev\B1_pristine_before_install.json"
if (Test-Path "$I\B1_plus_P2") { throw "$I\B1_plus_P2 already exists - remove it first" }
robocopy "$I\B1_pristine" "$I\B1_plus_P2" /E /NFL /NDL /NJH /NJS /NP | Out-Null
foreach ($f in $patch) { Copy-Item $f.FullName "$I\B1_plus_P2\amityhorror\Content\Paks\" }
"installed patch files: " + (($patch | ForEach-Object { "{0} ({1:N0} B)" -f $_.Name, $_.Length }) -join ", ") | Tee-Object "$Ev\installed_patch_files.txt"
& $Py "$Here\release_tools.py" snapshot "$I\B1_pristine" "$Ev\B1_pristine_after_install.json"
& $Py "$Here\release_tools.py" diff "$Ev\B1_pristine_before_install.json" "$Ev\B1_pristine_after_install.json"
"=== 4 run interior views on B1+P2"
$run = "D:\uegame\amityhorror_build\ShippingEvidence\runtime\P2_tests"
& $Py "$Here\eow_runtime_specs.py" $run views
& powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_pkg_test.ps1" -Package "$I\B1_plus_P2" -Spec "$run\spec_views.json" -Label views_B1_plus_P2

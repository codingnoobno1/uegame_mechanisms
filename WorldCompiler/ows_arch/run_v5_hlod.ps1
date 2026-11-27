# V5 HLOD independence lab (approved 2026-11-26). One step per call; every step leaves evidence in D:\uegame\amityhorror_build\V5_HLOD\<step>.
#   -Step setup    : HLOD package v1 -> source map EOW_HLODLab (PG + existing neighbours, no rebuild) -> WP convert (EOW_HLODLab_WP)
#                    -> HLOD setup+build -> inventory + source snapshots -> Shipping release H0 (cook, canonicalize, stage, -CreateRelease H0)
#   -Step s1..s7   : apply ONE change -> standard HLOD build (setup+build, not forced) -> inventory + source snapshots -> release Hn
#                    patched against H(n-1) (-generatepatch -basedonreleaseversion) -> report (changed sources, rebuilt HLOD actors,
#                    cooked diff, patch containers)
# Scenarios: s1 furniture (interior) · s2 interior lighting · s3 mission-only · s4 PG exterior colour · s5 PG exterior silhouette
#            · s6 HLOD-only optimisation (layer settings) · s7 neighbourhood: one neighbour's exterior colour
param([Parameter(Mandatory = $true)][string]$Step, [switch]$SkipSource)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Reg = "D:\uegame\amityhorror\WorldCompiler\design\EvolvableOpenWorld\registry"
$Bid = "ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7"
$Root = "D:\uegame\amityhorror_build\V5_HLOD"
$Ev = "$Root\$Step"
$MapDir = "D:\uegame\amityhorror\Content\Tricity_UT\OWS_Phase3A\Maps"
$WpMap = "/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_HLODLab_WP"
$Lock = "$Here\unreal_lock.ps1"
$Content = "D:\uegame\amityhorror\Content"
New-Item -ItemType Directory -Force $Ev | Out-Null
function Batches($spec, $rid = "") {
    if (-not $rid) { $rid = "v5-$Step-$(Get-Date -Format HHmmss)" }
    & powershell -NoProfile -ExecutionPolicy Bypass -File "$Here\run_batches.ps1" -RunId $rid -Batches $spec
    if ($LASTEXITCODE -ne 0) { throw "batch failed: $spec" }
}
function Commandlet($label, [string[]]$a) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "V5 $Step $label"
    if ($LASTEXITCODE -ne 0) { throw "lock busy" }
    try {
        $log = "$Ev\$label.log"
        $args2 = @("`"$Proj`"") + $a + @("-SCCProvider=None", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-abslog=`"$log`"")
        $p = Start-Process -FilePath $Cmd -ArgumentList $args2 -PassThru -Wait -NoNewWindow
        "{0} exit={1}" -f $label, $p.ExitCode
        if ($p.ExitCode -ne 0) { throw "$label failed (exit $($p.ExitCode)) - $log" }
    } finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
}
function StagedExterior($batch, $id) {
    # stage -> validate after reload -> promote (Phase 3A pipeline), then prove the aperture contract did not change
    $r = "v5-$Step-$(Get-Date -Format HHmmss)"
    Batches "${batch}:STAGE=1;ONLY_ID=$id$(if ($batch -eq 'enterable3') { ';EXTERIOR_ONLY=1' })" $r
    Batches "validate:STAGE_RUN_ID=$r;PROMOTE=1;VALIDATE_BATCHES=$batch" "$r-val"
    & $Py "$Here\aperture_compiler.py" | Tee-Object "$Ev\aperture_compiler.txt" | Out-Null
}
function HlodBuild() {
    Commandlet "hlod_build" @($WpMap, "-run=WorldPartitionBuilderCommandlet", "-Builder=WorldPartitionHLODsBuilder", "-SetupHLODs", "-BuildHLODs",
        "-AllowCommandletRendering", "-LogCmds=`"LogHLODBuilder Verbose, LogHLODHash Verbose, LogWorldPartitionHLODsBuilder Verbose`"")
}
function Snapshots() {
    Batches "hlod_inventory:WP_MAP=$WpMap"
    Copy-Item "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\batches\hlod_inventory_report.json" "$Ev\inventory.json" -Force
    & $Py "$Here\release_tools.py" snapshot "$Content\Tricity_UT\OWS_Phase3A" "$Ev\src_ows.json"
    & $Py "$Here\release_tools.py" snapshot "$Content\__ExternalActors__\Tricity_UT\OWS_Phase3A\Maps\EOW_HLODLab_WP" "$Ev\src_extactors.json"
    if (Test-Path "$Content\__ExternalObjects__\Tricity_UT\OWS_Phase3A\Maps\EOW_HLODLab_WP") {
        & $Py "$Here\release_tools.py" snapshot "$Content\__ExternalObjects__\Tricity_UT\OWS_Phase3A\Maps\EOW_HLODLab_WP" "$Ev\src_extobjects.json"
    }
}
function Release($tag, $base) {
    # V5 run 1 finding: -CreateRelease together with -generatepatch records release metadata that does not represent the full content,
    # so the next step's patch contained everything (~379 MB). Now: (1) patch-only stage against the previous FULL release,
    # (2) a separate full stage that creates this step's release. Both stage the same canonicalized cook.
    $ship = "D:\uegame\amityhorror\WorldCompiler\build_windows_sukhna_shipping.ps1"
    & powershell -NoProfile -ExecutionPolicy Bypass -File $ship -Tag "V5_$tag" -Steps "cook,canonicalize" -Maps $WpMap -Out "$Root\pkg_$tag"
    if ($LASTEXITCODE -ne 0) { throw "cook $tag failed" }
    if ($base) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $ship -Tag "V5_${tag}_patch" -Steps "stage" -Maps $WpMap -Out "$Root\pkg_${tag}_patch" -BasedOnRelease "V5_$base"
        if ($LASTEXITCODE -ne 0) { throw "patch stage $tag failed" }
    }
    & powershell -NoProfile -ExecutionPolicy Bypass -File $ship -Tag "V5_${tag}_full" -Steps "stage" -Maps $WpMap -Out "$Root\pkg_$tag" -CreateRelease "V5_$tag"
    if ($LASTEXITCODE -ne 0) { throw "release $tag failed" }
}
$order = @("setup", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "restore")
$prev = if ($Step -eq "setup") { $null } else { $order[[array]::IndexOf($order, $Step) - 1] }
$t0 = Get-Date
switch ($Step) {
    "setup" {
        if (-not $SkipSource) { Batches "hlodlab:ONLY_ID=$Bid;HLOD_PKG=$Reg\hlod\EOW_HLODLab_v1.json" }
        # grid ini for the convert commandlet: Antigravity's RoadLab 128 m pair unchanged (MainGrid + CollisionGrid, 12800 / 76800),
        # read-only copy of their ini (PG_Streaming_V3 doc 02) - no new grid names, no second coordinate system
        $tmpl = Get-Content "D:\uegame\amityhorror\Content\Tricity_UT\RoadLab\Maps\Tricity_RoadLab_128m_Src.ini"
        $tmpl | Set-Content -Encoding ascii "$MapDir\EOW_HLODLab.ini"
        # re-setup: remove the previous converted LAB map (our isolated lab only; guarded path) so the commandlet converts cleanly
        foreach ($p in "$MapDir\EOW_HLODLab_WP.umap", "$Content\__ExternalActors__\Tricity_UT\OWS_Phase3A\Maps\EOW_HLODLab_WP", "$Content\__ExternalObjects__\Tricity_UT\OWS_Phase3A\Maps\EOW_HLODLab_WP") {
            if ((Test-Path $p) -and $p -like "*OWS_Phase3A*EOW_HLODLab_WP*") { Remove-Item $p -Recurse -Force; "removed previous lab output $p" }
        }
        Commandlet "convert" @("/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_HLODLab", "-run=WorldPartitionConvertCommandlet", "-AllowCommandletRendering", "-ConversionSuffix")
        HlodBuild
    }
    "s1" {   # interior furniture: furniture package v3 = v2 layout re-planned (same contract); interior level only
        $fp2 = "$Reg\furniture\${Bid}_v2.json"; $fp3 = "$Reg\furniture\${Bid}_v3.json"
        & $Py -c "import json,sys; p=json.load(open(sys.argv[1],encoding='utf-8')); p['package_version']=3; p['reason']='V5 s1: study chairs turned 25 deg (interior-only layout tweak)'; [it.__setitem__('yaw_deg', it['yaw_deg']+25.0) for it in p['items'] if 'chair' in it['mesh'].lower()]; json.dump(p, open(sys.argv[2],'w',encoding='utf-8'), indent=1)" $fp2 $fp3
        Batches "interior_levels:ONLY_ID=$Bid;FURNITURE_PKG=$Reg\furniture\${Bid}_v3.json;INT_LIGHT=$Reg\lighting\${Bid}_v2.json"
        HlodBuild
    }
    "s2" {   # interior lighting v3 (warmer, brighter); interior level only
        $j = @{ schema = "tricity-interior-lighting-v1"; building_id = $Bid; package_version = 3; lumens = 5000.0; attenuation_radius_cm = 1000.0; temperature_k = 3200.0; reason = "V5 s2 interior lighting update"; requires_aperture_contract = 1 } | ConvertTo-Json
        [System.IO.File]::WriteAllText("$Reg\lighting\${Bid}_v3.json", $j, (New-Object System.Text.UTF8Encoding $false))
        Batches "interior_levels:ONLY_ID=$Bid;FURNITURE_PKG=$Reg\furniture\${Bid}_v3.json;INT_LIGHT=$Reg\lighting\${Bid}_v3.json"
        HlodBuild
    }
    "s3" {   # mission-only: rebuild the mission level (v2 marker) - not referenced by the HLOD lab map's buildings
        Batches "eow_mission:ONLY_ID=$Bid"
        HlodBuild
    }
    "s4" {   # PG exterior colour: palette variant 0 -> 2 (override data), contract must stay v1
        $ov = Get-Content "$Reg\overrides\$Bid.json" -Raw | ConvertFrom-Json
        $ov.fields.palette_variant = 2; $ov.version = [int]$ov.version + 1; $ov.reason = "V5 s4 exterior colour change"
        [System.IO.File]::WriteAllText("$Reg\overrides\$Bid.json", ($ov | ConvertTo-Json -Depth 5), (New-Object System.Text.UTF8Encoding $false))
        StagedExterior "enterable3" $Bid
        HlodBuild
    }
    "s5" {   # PG exterior silhouette: rooftop water tanks on (footprint, floors, apertures unchanged)
        $ov = Get-Content "$Reg\overrides\$Bid.json" -Raw | ConvertFrom-Json
        $ov.fields | Add-Member -NotePropertyName water_tanks -NotePropertyValue $true -Force; $ov.version = [int]$ov.version + 1; $ov.reason = "V5 s5 silhouette change"
        [System.IO.File]::WriteAllText("$Reg\overrides\$Bid.json", ($ov | ConvertTo-Json -Depth 5), (New-Object System.Text.UTF8Encoding $false))
        StagedExterior "enterable3" $Bid
        HlodBuild
    }
    "s6" {   # HLOD-only optimisation: HLOD package v2 (layer settings), no building asset touched
        Batches "hlod_layers:HLOD_PKG=$Reg\hlod\EOW_HLODLab_v2.json"
        HlodBuild
    }
    "s7" {   # neighbourhood: one neighbour's exterior colour (override), rebuilt alone
        $nb = (Get-Content "$Root\setup\neighbour.txt" -Raw).Trim()
        $p = "$Reg\overrides\$nb.json"
        $ov = if (Test-Path $p) { Get-Content $p -Raw | ConvertFrom-Json } else { [pscustomobject]@{ building_id = $nb; version = 0; fields = [pscustomobject]@{} } }
        $ov.fields | Add-Member -NotePropertyName palette_variant -NotePropertyValue 1 -Force; $ov.version = [int]$ov.version + 1
        $ov | Add-Member -NotePropertyName reason -NotePropertyValue "V5 s7 neighbourhood update" -Force
        [System.IO.File]::WriteAllText($p, ($ov | ConvertTo-Json -Depth 5), (New-Object System.Text.UTF8Encoding $false))
        StagedExterior "one_exterior" $nb
        HlodBuild
    }
    "restore" {   # rollback of the exterior scenarios: pre-V5 overrides back (saved in V5_HLOD\pre_v5_overrides), rebuild PG + neighbour
        $nb = (Get-Content "$Root\setup\neighbour.txt" -Raw).Trim()
        Copy-Item "$Root\pre_v5_overrides\$Bid.json" "$Reg\overrides\$Bid.json" -Force
        if (Test-Path "$Root\pre_v5_overrides\$nb.json") { Copy-Item "$Root\pre_v5_overrides\$nb.json" "$Reg\overrides\$nb.json" -Force }
        elseif (Test-Path "$Reg\overrides\$nb.json") { Move-Item "$Reg\overrides\$nb.json" "$Ev\removed_override_$nb.json" -Force }
        StagedExterior "enterable3" $Bid
        StagedExterior "one_exterior" $nb
        # interior back to the state before V5 (furniture v2 + lighting v2, as released in Shipping B1+P2)
        Batches "interior_levels:ONLY_ID=$Bid;FURNITURE_PKG=$Reg\furniture\${Bid}_v2.json;INT_LIGHT=$Reg\lighting\${Bid}_v2.json"
        HlodBuild
    }
    default { throw "unknown step $Step" }
}
Snapshots
Release $Step.Replace("setup", "H0") $(if ($prev) { $prev.Replace("setup", "H0") } else { $null })
& $Py "$Here\v5_report.py" $Root $Step
"step $Step done in {0:N1} min" -f ((Get-Date) - $t0).TotalMinutes

# Optimised Windows Shipping package with the Sukhna Lake maps (Realism + Stab) - split pipeline (doc 19, approved 2026-11-26):
#   compile -> cook -> canonicalize (deterministic shader archives) -> stage + pak/IoStore + package + archive -> post (minimap data, launchers)
# Release configuration is unchanged from the single-call version (Shipping, -pak -iostore -compressed -package -archive -nodebuginfo
# -prereqs, -noxgeshadercompile, RAM-safe compile). Previous script: Checkpoints\20261126_pre_shipping_split\build_windows_sukhna_shipping.ps1.orig
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\build_windows_sukhna_shipping.ps1                       (all steps)
#   ... -Steps cook,canonicalize -Tag cookB                                                                       (repeat cook only)
#   ... -CreateRelease R1 -Out <dir>          base release (keeps Releases\R1 metadata for patching)
#   ... -BasedOnRelease R1 -Out <dir>         patch build against R1 (-generatepatch)
# Every run writes evidence to D:\uegame\amityhorror_build\ShippingEvidence\<Tag>: logs, shader canonicalize report, cooked + package snapshots.
param(
    [string[]]$Steps = @("compile", "cook", "canonicalize", "stage", "post"),
    [string]$Maps = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism+/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab",
    [string]$Out = "D:\uegame\amityhorror_build\Sukhna_Shipping",
    [string]$Tag = (Get-Date -Format "yyyyMMdd_HHmmss"),
    [string]$CreateRelease = "",
    [string]$BasedOnRelease = "",
    [string]$ReleaseRoot = "D:\uegame\amityhorror_build\Releases",
    [switch]$NoIoStore
)
$ErrorActionPreference = "Stop"
$Steps = @($Steps | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Cooked = "D:\uegame\amityhorror\Saved\Cooked\Windows"
$Ows = "D:\uegame\amityhorror\WorldCompiler\ows_arch"
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Ev = "D:\uegame\amityhorror_build\ShippingEvidence\$Tag"
$Lock = "$Ows\unreal_lock.ps1"
New-Item -ItemType Directory -Force $Ev, $Out | Out-Null
"steps=$($Steps -join ',') maps=$Maps out=$Out create=$CreateRelease basedon=$BasedOnRelease iostore=$(-not $NoIoStore)" | Tee-Object "$Ev\00_params.txt"
function UAT($log, [string[]]$a) {
    & "$Engine\Build\BatchFiles\RunUAT.bat" @a 2>&1 | Tee-Object -FilePath $log | Select-Object -Last 12
    if ($LASTEXITCODE -ne 0) { throw "UAT failed (exit $LASTEXITCODE) - see $log" }
}
function Canon($label) {
    & $Py "$Ows\shader_archive_tool.py" canonicalize --report "$Ev\shader_canonicalize_$label.json" "$Cooked\amityhorror"
    if ($LASTEXITCODE -ne 0) { throw "shader archive canonicalize refused/failed (exit $LASTEXITCODE) - see $Ev\shader_canonicalize_$label.json" }
}
$common = @("BuildCookRun", "-project=$Proj", "-noP4", "-platform=Win64", "-clientconfig=Shipping", "-skipbuild", "-nocompileeditor", "-unattended", "-utf8output")
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "Shipping pipeline $Tag ($($Steps -join ','))"
if ($LASTEXITCODE -ne 0) { throw "Unreal lock busy; not building." }
$t0 = Get-Date
try {
    if ($Steps -contains "compile") {
        # Shipping game target (RAM-safe: no XGE, 3 parallel actions on 16 GB)
        & "$Engine\Build\BatchFiles\Build.bat" amityhorror Win64 Shipping "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 |
            Tee-Object -FilePath "$Ev\01_compile_shipping.log" | Select-Object -Last 8
        if ($LASTEXITCODE -ne 0) { throw "Shipping compile failed (exit $LASTEXITCODE) - see $Ev\01_compile_shipping.log" }
        "compile done after {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds
    }
    if ($Steps -contains "cook") {
        UAT "$Ev\02_cook.log" ($common + @("-cook", "-map=$Maps", "-AdditionalCookerOptions=-noxgeshadercompile"))
        "cook done after {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds
    }
    if ($Steps -contains "canonicalize") {
        Canon "after_cook"
        & $Py "$Ows\release_tools.py" snapshot $Cooked "$Ev\cooked_snapshot.json"
    }
    if ($Steps -contains "stage") {
        Canon "before_stage"   # guard: idempotent; must report 'unchanged' when the canonicalize step ran after the cook
        $st = $common + @("-skipcook", "-map=$Maps", "-stage", "-pak", "-compressed", "-package", "-archive", "-archivedirectory=$Out", "-nodebuginfo", "-prereqs")
        if (-not $NoIoStore) { $st += "-iostore" }
        if ($CreateRelease) { $st += @("-createreleaseversion=$CreateRelease", "-createreleaseversionroot=$ReleaseRoot\$CreateRelease") }
        if ($BasedOnRelease) { $st += @("-generatepatch", "-basedonreleaseversion=$BasedOnRelease", "-basedonreleaseversionroot=$ReleaseRoot\$BasedOnRelease") }
        UAT "$Ev\03_stage_package.log" $st
        "stage/package done after {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds
    }
} finally {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows"
}
if ($Steps -contains "post") {
    $root = Get-ChildItem $Out -Directory | Where-Object { Test-Path (Join-Path $_.FullName "amityhorror.exe") } | Select-Object -First 1
    if ($root) {
        # Minimap vector data: AmityMinimap.cpp reads raw JSON from <ProjectDir>/WorldCompiler/WorldData at runtime (not cooked assets)
        $wd = "D:\uegame\amityhorror\WorldCompiler\WorldData"
        $dst = Join-Path $root.FullName "amityhorror\WorldCompiler\WorldData"
        foreach ($reg in "chandigarh_sukhna_realism", "chandigarh_sukhna_stab") {
            New-Item -ItemType Directory -Force "$dst\Compiled\$reg" | Out-Null
            Get-ChildItem "$wd\Compiled\$reg" -File | Where-Object { $_.Name -in "roads.json", "buildings.json", "buildings_3d.json", "landuse.json", "terrain_override_registry.json" } |
                Copy-Item -Destination "$dst\Compiled\$reg" -Force
        }
        Copy-Item "$wd\places_resolved.json" $dst -Force
        "@echo off`r`nstart `"`" `"%~dp0amityhorror.exe`" -TricityStartMap=/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism" | Set-Content -Encoding ascii (Join-Path $root.FullName "Play_Sukhna_Realism.bat")
        "@echo off`r`nstart `"`" `"%~dp0amityhorror.exe`" -TricityStartMap=/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab" | Set-Content -Encoding ascii (Join-Path $root.FullName "Play_Sukhna_Stab.bat")
        & $Py "$Ows\release_tools.py" snapshot $root.FullName "$Ev\package_snapshot.json"
        "package: {0}  size: {1:N2} GB" -f $root.FullName, ((Get-ChildItem -Recurse $root.FullName -File | Measure-Object Length -Sum).Sum / 1GB)
    }
}
"total {0:N0} s  evidence: {1}" -f ((Get-Date) - $t0).TotalSeconds, $Ev

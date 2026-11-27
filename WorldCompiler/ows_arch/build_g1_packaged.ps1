# Package isolated G1 Portal Engine standalone Windows executable (UE 5.3.2, cooked WP map + dynamic interior sublevel).
# Does NOT touch production maps or Tricity_Master. Respects shared unreal_lock.ps1.
param(
    [string]$Config = "Development",
    [string]$OutDir = "D:\uegame\amityhorror_build\V4_G1_Hardened\Packaged_Win64",
    [string]$EvDir = "D:\uegame\amityhorror_build\V4_G1_Hardened\PackageLogs",
    [switch]$SkipLock
)
$ErrorActionPreference = "Stop"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Lock = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
$Maps = "/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP+/Game/Tricity_UT/GameplayLabs/G1/L_INT_EXP_PG_001"
New-Item -ItemType Directory -Force $OutDir, $EvDir | Out-Null

if (-not $SkipLock) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "antigravity-g1" -Purpose "G1 packaged $Config build + cook + stage"
    if ($LASTEXITCODE -ne 0) { throw "Unreal lock busy; refusing to launch." }
}
$t0 = Get-Date
try {
    Write-Host "=== 1/2 Compiling amityhorror Win64 $Config (RAM-safe: -NoXGE -MaxParallelActions=3) ==="
    & "$Engine\Build\BatchFiles\Build.bat" amityhorror Win64 $Config "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 |
        Tee-Object -FilePath "$EvDir\01_compile_$Config.log" | Select-Object -Last 10
    if ($LASTEXITCODE -ne 0) { throw "Compile failed ($LASTEXITCODE) - see $EvDir\01_compile_$Config.log" }
    Write-Host ("Compile done in {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds)

    Write-Host "=== 2/2 Cooking, Staging, Packing & Archiving G1 maps ($Maps) ==="
    $uatArgs = @(
        "BuildCookRun",
        "-project=$Proj",
        "-noP4",
        "-platform=Win64",
        "-clientconfig=$Config",
        "-skipbuild",
        "-nocompileeditor",
        "-cook",
        "-map=$Maps",
        "-AdditionalCookerOptions=-noxgeshadercompile",
        "-stage",
        "-pak",
        "-iostore",
        "-compressed",
        "-package",
        "-archive",
        "-archivedirectory=$OutDir",
        "-unattended",
        "-utf8output"
    )
    & "$Engine\Build\BatchFiles\RunUAT.bat" @uatArgs 2>&1 |
        Tee-Object -FilePath "$EvDir\02_cook_stage_$Config.log" | Select-Object -Last 15
    if ($LASTEXITCODE -ne 0) { throw "RunUAT BuildCookRun failed ($LASTEXITCODE) - see $EvDir\02_cook_stage_$Config.log" }
    Write-Host ("Package complete in {0:N0} s -> $OutDir" -f ((Get-Date) - $t0).TotalSeconds)
} finally {
    if (-not $SkipLock) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "antigravity-g1"
    }
}

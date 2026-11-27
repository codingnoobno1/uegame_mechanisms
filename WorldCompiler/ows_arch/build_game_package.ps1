# Build the game exe + a standalone packaged game (Development, Win64) from Config/DefaultGame.ini MapsToCook.
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\ows_arch\build_game_package.ps1 [-Config Development|Shipping] [-SkipSmoke]
# Takes D:\uegame\UNREAL_EXCLUSIVE.lock with a unique token (waits; never takes over a live lock). Every step checks $LASTEXITCODE.
# Output: D:\uegame\amityhorror_build\Game_<Config>_<yyyyMMdd_HHmm>\Windows\  (+ build_report.json, logs)
param([ValidateSet("Development", "Shipping")][string]$Config = "Development", [switch]$SkipSmoke, [int]$WaitMinutes = 240)
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Lock = "$Here\unreal_lock.ps1"; $LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
$Out = "D:\uegame\amityhorror_build\Game_${Config}_$(Get-Date -Format yyyyMMdd_HHmm)"
New-Item -ItemType Directory -Force $Out | Out-Null
$Report = [ordered]@{ config = $Config; out = $Out; started = (Get-Date).ToString("o") }
function Save { $tmp = "$Out\build_report.json.tmp"; ($Report | ConvertTo-Json -Depth 6) | Set-Content -Encoding utf8 $tmp; Move-Item -Force $tmp "$Out\build_report.json" }
function Fail($msg) { $Report.status = "FAILED"; $Report.error = $msg; Save; throw $msg }

# maps exactly as configured (no config change)
$Maps = (Select-String -Path "D:\uegame\amityhorror\Config\DefaultGame.ini" -Pattern '^\+MapsToCook=\(FilePath="([^"]+)"\)' | ForEach-Object { $_.Matches[0].Groups[1].Value }) -join "+"
if (-not $Maps) { Fail "no MapsToCook in DefaultGame.ini" }
$Report.maps = $Maps.Split("+"); Save

$token = "claude-ows:game_package:{0}" -f ([guid]::NewGuid().ToString("N").Substring(0, 8))
$deadline = (Get-Date).AddMinutes($WaitMinutes)
while ($true) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $token -Purpose "build + package game ($Config)" | Out-Null
    if ($LASTEXITCODE -eq 0) { Start-Sleep -Milliseconds 300; if ((Get-Content $LockFile -Raw | ConvertFrom-Json).owner -eq $token) { break } }
    if ((Get-Date) -gt $deadline) { Fail "Unreal lock busy after $WaitMinutes min" }
    if (((Get-Date).Second % 60) -lt 5) { "$(Get-Date -Format HH:mm:ss) lock busy - waiting" }; Start-Sleep -Seconds 5
}
try {
    $Report.status = "building"; Save
    $uat = @("BuildCookRun", "-project=$Proj", "-noP4", "-platform=Win64", "-clientconfig=$Config", "-build", "-cook", "-map=$Maps",
             "-AdditionalCookerOptions=-noxgeshadercompile", "-stage", "-pak", "-iostore", "-compressed", "-archive", "-archivedirectory=$Out",
             "-prereqs", "-unattended", "-utf8output")
    if ($Config -eq "Shipping") { $uat += "-nodebuginfo" }
    $t0 = Get-Date
    & "$Engine\Build\BatchFiles\RunUAT.bat" @uat 2>&1 | Tee-Object -FilePath "$Out\buildcookrun.log" | Select-String -Pattern "BUILD SUCCESSFUL|BUILD FAILED|Error:|ERROR:|Cook:|Took " | Select-Object -Last 15 | ForEach-Object { $_.Line }
    if ($LASTEXITCODE -ne 0) { Fail "RunUAT BuildCookRun exit $LASTEXITCODE (see $Out\buildcookrun.log)" }
    $Report.buildcookrun_minutes = [math]::Round(((Get-Date) - $t0).TotalMinutes, 1)
    $exe = Get-ChildItem -Recurse -Path $Out -Filter "amityhorror*.exe" | Where-Object { $_.FullName -match "Binaries\\Win64" } | Select-Object -First 1
    $root = Get-ChildItem -Recurse -Path $Out -Filter "amityhorror.exe" | Where-Object { $_.DirectoryName -notmatch "Binaries" } | Select-Object -First 1
    if (-not $exe) { Fail "packaged game exe not found under $Out" }
    $paks = Get-ChildItem -Recurse -Path $Out -Include *.pak, *.utoc, *.ucas
    $Report.exe = $exe.FullName; $Report.launcher = if ($root) { $root.FullName } else { $exe.FullName }
    $Report.exe_sha256 = (Get-FileHash -Algorithm SHA256 $exe.FullName).Hash.ToLower()
    $Report.containers = @($paks | ForEach-Object { [ordered]@{ file = $_.Name; mb = [math]::Round($_.Length / 1MB, 1) } })
    $Report.package_gb = [math]::Round(((Get-ChildItem -Recurse $Out -File | Measure-Object Length -Sum).Sum) / 1GB, 2)
    Save
    if (-not $SkipSmoke) {
        # smoke launch: default start map, 60 s, then close; must not log the plugin/module failure
        $Report.status = "smoke"; Save
        $p = Start-Process -FilePath $Report.launcher -ArgumentList @("-windowed", "-ResX=1280", "-ResY=720", "-log", "-unattended", "-nosound") -PassThru
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action attach -UnrealPid $p.Id | Out-Null
        Start-Sleep -Seconds 60
        $alive = -not $p.HasExited
        if ($alive) { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }
        Get-Process | Where-Object { $_.Path -like "$Out*" } | Stop-Process -Force -ErrorAction SilentlyContinue
        $log = Get-ChildItem -Recurse -Path $Out -Filter "amityhorror.log" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        $txt = if ($log) { Get-Content $log.FullName -Raw } else { "" }
        $Report.smoke = [ordered]@{
            alive_after_60s = $alive; log = if ($log) { $log.FullName } else { $null }
            plugin_load_errors = @([regex]::Matches($txt, "LogPluginManager: Error: [^\r\n]+") | ForEach-Object Value)
            fatal = [bool]($txt -match "Fatal error|Assertion failed|Unhandled Exception")
            map_loaded = [bool]($txt -match "LoadMap: .*1stfloorclass|Browse: .*1stfloorclass|LogLoad: Took .* to LoadMap") }
        if (-not $alive -or $Report.smoke.fatal -or $Report.smoke.plugin_load_errors.Count) { Fail ("smoke test failed: " + ($Report.smoke | ConvertTo-Json -Compress)) }
    }
    $Report.status = "done"; $Report.finished = (Get-Date).ToString("o"); Save
} finally {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner $token | Out-Null
}
($Report | ConvertTo-Json -Depth 6)

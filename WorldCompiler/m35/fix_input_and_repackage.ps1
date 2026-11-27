# One-off (2026-11-26): vehicle input + radar fix for the FreeRoam package.
# compile editor+game -> set BP_TricityM35GameMode.VehicleInputContext (hard ref, so IMC_Default is cooked) -> re-run FreeRoam package stage.
$ErrorActionPreference = "Stop"
$Root = "D:\uegame\amityhorror"; $Proj = "$Root\amityhorror.uproject"; $Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Lock = "$Root\WorldCompiler\ows_arch\unreal_lock.ps1"; $Run = "D:\uegame\amityhorror_build\FreeRoam\run_20261126_182416"
$tok = "claude-ows:freeroam:inputfix:{0}" -f ([guid]::NewGuid().ToString("N").Substring(0, 8))
while ($true) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $tok -Purpose "FreeRoam input fix: compile + BP edit" | Out-Null
    if ($LASTEXITCODE -eq 0 -and ((Get-Content D:\uegame\UNREAL_EXCLUSIVE.lock -Raw | ConvertFrom-Json).owner -eq $tok)) { break }
    Start-Sleep 10
}
try {
    foreach ($t in "amityhorrorEditor", "amityhorror") {
        & "$Engine\Build\BatchFiles\Build.bat" $t Win64 Development "-Project=$Proj" -WaitMutex 2>&1 | Tee-Object "$Run\inputfix_compile_$t.log" | Select-Object -Last 3
        if ($LASTEXITCODE -ne 0) { throw "compile $t exit $LASTEXITCODE" }
    }
    $log = "$Run\inputfix_bp.log"
    $p = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -NoNewWindow -ArgumentList @("`"$Proj`"",
        "-ExecutePythonScript=`"$Root\WorldCompiler\m35\set_m35_gamemode_input.py`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu", "-abslog=`"$log`"")
    $null = $p.Handle; $p.WaitForExit()
    $line = Select-String -Path $log -Pattern "\[M35_GM_INPUT\]" | Select-Object -Last 1
    "BP: $($line.Line)"
    if (-not $line -or $line.Line -notmatch "saved=True" -or $line.Line -match "set=None") { throw "BP_TricityM35GameMode input not set (see $log)" }
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner $tok | Out-Null }

# re-run the FreeRoam package stage (the runner takes the lock itself); wait while the packaged game is open
while (Get-Process amityhorror -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "D:\uegame\amityhorror_build\FreeRoam_Arcade_Win64\*" }) { Start-Sleep 10 }
$m = Get-Content "$Run\manifest.json" -Raw | ConvertFrom-Json
$m.stages.PSObject.Properties.Remove("package")
$m | ConvertTo-Json -Depth 20 | Set-Content -Encoding utf8 "$Run\manifest.json"
& powershell -NoProfile -ExecutionPolicy Bypass -Command "& '$Root\WorldCompiler\m35\run_freeroam.ps1' -ResumeRun '$Run' -WaitMinutes 600 -Stages package"
if ($LASTEXITCODE -ne 0) { throw "package stage exit $LASTEXITCODE" }
"REPACKAGED OK"

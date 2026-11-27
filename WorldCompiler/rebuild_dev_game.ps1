# Rebuild the Development game exe the user plays (Binaries\Win64\amityhorror.exe over Saved\Cooked) after plugin changes,
# re-cook every menu map + Sukhna, then launch the game. Takes over the shared lock only if it is stale (owner PID dead).
$ErrorActionPreference = "Stop"
$Engine = "C:\Program Files\Epic Games\UE_5.3\Engine"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Logs = "D:\uegame\amityhorror\Saved\TricityCaptures\DevGameRebuild"
$Lock = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
New-Item -ItemType Directory -Force $Logs | Out-Null
if (Get-Process | Where-Object { $_.ProcessName -match 'UnrealEditor|amityhorror' }) { throw "an Unreal/game process is running; not rebuilding" }
$lf = "D:\uegame\UNREAL_EXCLUSIVE.lock"
if (Test-Path $lf) {
    $l = Get-Content $lf -Raw | ConvertFrom-Json
    if ($l.pid -and (Get-Process -Id $l.pid -ErrorAction SilentlyContinue)) { throw "lock held by live process $($l.pid) ($($l.owner))" }
    "taking over stale lock (owner=$($l.owner), pid $($l.pid) not running)"
    Remove-Item $lf
}
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "rebuild Development game exe + cook for user play"
if ($LASTEXITCODE -ne 0) { throw "lock busy" }
$t0 = Get-Date
try {
    & "$Engine\Build\BatchFiles\Build.bat" amityhorror Win64 Development "-Project=$Proj" -WaitMutex -NoXGE -MaxParallelActions=3 2>&1 |
        Tee-Object -FilePath "$Logs\01_compile_game_development.log" | Select-Object -Last 6
    if ($LASTEXITCODE -ne 0) { throw "game compile failed - $Logs\01_compile_game_development.log" }
    "compile done after {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds
    $maps = @("/Game/newmaps/1stfloorclass", "/Game/newmaps/gfloor/GATE1", "/Game/newmaps/gfloor/gfloorinterior1", "/Game/newmaps/gfloor/part1",
              "/Game/newmaps/gfloor/part2", "/Game/newmaps/HorrorBlock_GroundFloor", "/Game/newmaps/hostlefloors", "/Game/newmaps/LIFT",
              "/Game/Tricity_UT/MasterWorld/Tricity_Master", "/Game/Tricity_UT/Simulation/Tricity_VehicleLab", "/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab",
              "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism", "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab") -join "+"
    $p = Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList @("`"$Proj`"", "-run=cook", "-targetplatform=Windows", "-map=$maps",
          "-noxgeshadercompile", "-unattended", "-nop4", "-utf8output", "-abslog=`"$Logs\02_cook.log`"") -PassThru -NoNewWindow
    $null = $p.Handle
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action attach -UnrealPid $p.Id | Out-Null
    $p.WaitForExit()
    "cook exit {0} after {1:N0} s total" -f $p.ExitCode, ((Get-Date) - $t0).TotalSeconds
    Select-String -Path "$Logs\02_cook.log" -Pattern "Success - \d+ error|Warning/Error Summary|Cooked packages \d+ Packages Remain 0" | Select-Object -Last 3 | ForEach-Object { $_.Line }
    if ($p.ExitCode -ne 0) { throw "cook failed (exit $($p.ExitCode)) - $Logs\02_cook.log" }
} finally {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows"
}
"cooked maps:"; Get-ChildItem D:\uegame\amityhorror\Saved\Cooked\Windows\amityhorror\Content -Recurse -Filter *.umap | ForEach-Object { "  " + $_.Name }

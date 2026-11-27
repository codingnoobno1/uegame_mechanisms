# Sanctioned lock-coordinated runner for RoadLab M2 UE 5.3.2 build + World Partition conversion.
# Strictly uses WorldCompiler/ows_arch/unreal_lock.ps1 (acquire -> attach -> release).
# If another owner holds UNREAL_EXCLUSIVE.lock, waits cleanly on OS FileSystemWatcher Deleted event.
$ErrorActionPreference = "Stop"
$LockScript = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
$Owner = "antigravity-m2"
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\RoadLab_M2\logs"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

function Acquire-LockEventDriven([string]$Purpose, [int]$MaxWaitMinutes = 12) {
    $deadline = (Get-Date).AddMinutes($MaxWaitMinutes)
    while ((Get-Date) -lt $deadline) {
        $out = & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action acquire -Owner $Owner -Purpose $Purpose
        if ($LASTEXITCODE -eq 0) {
            Write-Host "[RoadLabRunner] $out"
            return $true
        }
        Write-Host "[RoadLabRunner] Waiting for lock release: $out"
        $remMs = [int][Math]::Min(60000, [Math]::Max(1000, ($deadline - (Get-Date)).TotalMilliseconds))
        $fsw = New-Object System.IO.FileSystemWatcher "D:\uegame", "UNREAL_EXCLUSIVE.lock"
        try {
            $null = $fsw.WaitForChanged([System.IO.WatcherChangeTypes]::Deleted, $remMs)
        } finally {
            $fsw.Dispose()
        }
    }
    throw "Timed out waiting for UNREAL_EXCLUSIVE.lock after $MaxWaitMinutes min"
}

$acquired = $false
try {
    $acquired = Acquire-LockEventDriven "RoadLab M2 UE build + WP convert (128m/252m/256m)" 12

    $cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    $log = Join-Path $LogDir "setup_road_lab_ue.log"
    $args = @(
        '"D:\uegame\amityhorror\amityhorror.uproject"',
        '-ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/setup_road_lab_ue.py"',
        '-unattended',
        '-nosplash',
        '-noxgeshadercompile',
        '-nop4',
        "-abslog=`"$log`""
    )
    Write-Host "[RoadLabRunner] Starting setup_road_lab_ue.py ..."
    $t0 = Get-Date
    $p = Start-Process -FilePath $cmd -ArgumentList $args -PassThru -NoNewWindow
    & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action attach -Owner $Owner -UnrealPid $p.Id | Out-Null
    $p.WaitForExit()
    $sec = [int]((Get-Date) - $t0).TotalSeconds
    Write-Host "[RoadLabRunner] setup_road_lab_ue exit=$($p.ExitCode) in ${sec}s"
    if ($p.ExitCode -ne 0) {
        Select-String -Path $log -Pattern "RoadLab|Error:|FAILED|Traceback" | Select-Object -Last 30
        throw "setup_road_lab_ue.py failed with exit $($p.ExitCode)"
    }
    Select-String -Path $log -Pattern "\[RoadLab\]" | Select-Object -Last 20

    Write-Host "[RoadLabRunner] Running convert_roadlab_wp.ps1 ..."
    & powershell -NoProfile -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\convert_roadlab_wp.ps1 -SkipLock -Owner $Owner
    if ($LASTEXITCODE -ne 0) {
        throw "convert_roadlab_wp.ps1 failed with exit $LASTEXITCODE"
    }
    Write-Host "[RoadLabRunner] BUILD + WP CONVERSION COMPLETE!"
}
finally {
    if ($acquired) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action release -Owner $Owner
    }
}

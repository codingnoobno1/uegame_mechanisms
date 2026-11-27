# Master Locked Pipeline for Tricity M3 + Track G1 + Track G2 (UE 5.3.2)
# Respects D:\uegame\UNREAL_EXCLUSIVE.lock strictly (waits cleanly if Claude holds lock, never kills/steals).
param(
    [switch]$SkipCompile,
    [switch]$SkipAutoTests,
    [switch]$SkipLabs,
    [switch]$SkipCorridorBuild,
    [switch]$SkipCorridorDrive
)
$ErrorActionPreference = "Stop"
$LockScript = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
$UBT = "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\M3_MasterPipeline\logs"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

$Owner = "antigravity-m3-g1-g2"

# Wait politely up to 15 minutes for UNREAL_EXCLUSIVE.lock if another agent holds it
$acquired = $false
for ($attempt = 1; $attempt -le 90; $attempt++) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action acquire -Owner $Owner -Purpose "M3/G1/G2 C++ compile, tests, RefRoadLab, GameplayLab, and LV_Tricity_82A_Sukhna_Corridor"
    if ($LASTEXITCODE -eq 0) {
        $acquired = $true
        break
    }
    Write-Output "[WaitLock] Attempt $attempt/90: lock busy, waiting 10s..."
    Start-Sleep -Seconds 10
}
if (-not $acquired) { throw "Could not acquire UNREAL_EXCLUSIVE.lock after 900s" }

function Invoke-LockedUE([string[]]$ProcArgs, [string]$Tag) {
    $t0 = Get-Date
    $p = Start-Process -FilePath $Cmd -ArgumentList $ProcArgs -PassThru -NoNewWindow
    $null = $p.Handle
    & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action attach -Owner $Owner -UnrealPid $p.Id | Out-Null
    $p.WaitForExit()
    $p.Refresh()
    $sec = ((Get-Date) - $t0).TotalSeconds
    "{0} exit={1} ({2:N1}s)" -f $Tag, $p.ExitCode, $sec
    if ($p.ExitCode -ne 0) { throw "$Tag failed (exit=$($p.ExitCode))" }
}

try {
    if (-not $SkipCompile) {
        Write-Output "=== [0/6] Ensuring TricityAnimation plugin is enabled in amityhorror.uproject ==="
        & $Py -c "
import json
from pathlib import Path
p = Path(r'D:\uegame\amityhorror\amityhorror.uproject')
doc = json.loads(p.read_text(encoding='utf-8-sig'))
names = {x.get('Name') for x in doc.get('Plugins', [])}
changed = False
for req in ('TricityVehicleInteraction', 'TricityAnimation'):
    if req not in names:
        doc['Plugins'].append({'Name': req, 'Enabled': True})
        changed = True
if changed:
    p.write_text(json.dumps(doc, indent=4) + '\n', encoding='utf-8')
    print('Updated amityhorror.uproject with TricityAnimation')
else:
    print('amityhorror.uproject already up to date')
"
        Write-Output "=== [1/6] Compiling C++ Editor (amityhorrorEditor Win64 Development) ==="
        $logUbt = Join-Path $LogDir "ubt_compile.log"
        $p = Start-Process -FilePath $UBT -ArgumentList @(
            "amityhorrorEditor", "Win64", "Development",
            "-Project=`"$Proj`"", "-WaitMutex", "-FromMsBuild"
        ) -PassThru -NoNewWindow -RedirectStandardOutput $logUbt -RedirectStandardError (Join-Path $LogDir "ubt_compile_err.log")
        $null = $p.Handle
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action attach -Owner $Owner -UnrealPid $p.Id | Out-Null
        $p.WaitForExit()
        $p.Refresh()
        Get-Content $logUbt | Select-Object -Last 25
        if ($p.ExitCode -ne 0) { throw "UBT compile failed (exit=$($p.ExitCode))" }
    }

    if (-not $SkipAutoTests) {
        Write-Output "=== [2/6] Running UE 5.3.2 C++ Automation Tests (Tricity.*) ==="
        $repDir = "D:\uegame\amityhorror\WorldCompiler\design\RoadArchitecture\M3_Delivery\data\automation_tests"
        New-Item -ItemType Directory -Force -Path $repDir | Out-Null
        $logAuto = Join-Path $LogDir "automation_tests.log"
        Invoke-LockedUE @(
            "`"$Proj`"",
            "-ExecCmds=`"Automation RunTests Tricity; Quit`"",
            "-ReportExportPath=`"$repDir`"",
            "-unattended", "-nosplash", "-nop4", "-NullRHI",
            "-abslog=`"$logAuto`""
        ) "UE53 Automation Tests"
        Select-String -Path $logAuto -Pattern "Test Completed|Result=|Tricity\." | Select-Object -Last 30 | ForEach-Object { $_.Line }
    }

    if (-not $SkipLabs) {
        Write-Output "=== [3/6] Building M3.4 RefRoadLab & Track G1/G2 GameplayLab (RHD Hero Sedan + DataAssets) ==="
        Invoke-LockedUE @(
            "`"$Proj`"",
            "-ExecutePythonScript=`"D:\uegame\amityhorror\WorldCompiler\setup_ref_road_lab_ue.py`"",
            "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
            "-abslog=`"$(Join-Path $LogDir 'setup_ref_road_lab.log')`""
        ) "M3.4 RefRoadLab Build"

        Invoke-LockedUE @(
            "`"$Proj`"",
            "-ExecutePythonScript=`"D:\uegame\amityhorror\WorldCompiler\setup_gameplay_lab_ue.py`"",
            "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
            "-abslog=`"$(Join-Path $LogDir 'setup_gameplay_lab.log')`""
        ) "G1/G2 GameplayLab Build"

        Write-Output "=== [4/6] Capturing Live 1080p Evidence on RefRoadLab & GameplayLab ==="
        & $Py "D:\uegame\amityhorror\WorldCompiler\run_reflab_and_gameplaylab_captures.py" --skip-lock
        if ($LASTEXITCODE -ne 0) { throw "run_reflab_and_gameplaylab_captures.py failed" }
    }

    if (-not $SkipCorridorBuild) {
        Write-Output "=== [5/6] Building LV_Tricity_82A_Sukhna_Corridor & Hybrid Multi-Grid WP Conversion ==="
        Invoke-LockedUE @(
            "`"$Proj`"",
            "-ExecutePythonScript=`"D:\uegame\amityhorror\WorldCompiler\setup_corridor_82a_sukhna_ue.py`"",
            "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
            "-abslog=`"$(Join-Path $LogDir 'setup_corridor_m35.log')`""
        ) "M3.5 Corridor UE Build"

        & "D:\uegame\amityhorror\WorldCompiler\convert_corridor_wp.ps1" -SkipLock -Owner $Owner
        if ($LASTEXITCODE -ne 0) { throw "convert_corridor_wp.ps1 failed" }
    }

    if (-not $SkipCorridorDrive) {
        Write-Output "=== [6/6] Running Uninterrupted Amity->Sukhna Drive, Video Encode & RTX 4060 Benchmarks ==="
        & $Py "D:\uegame\amityhorror\WorldCompiler\run_m35_corridor_drive_and_video.py" --skip-lock
        if ($LASTEXITCODE -ne 0) { throw "run_m35_corridor_drive_and_video.py failed" }
    }

    Write-Output "=== MASTER M3 + G1 + G2 PIPELINE COMPLETE ==="
}
finally {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action release -Owner $Owner | Out-Null
}

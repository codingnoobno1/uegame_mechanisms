# Master locked runner for Phase M3.0 Live UE 5.3.2 Verification:
#   1. setup_road_lab_m30_ue.py (Fix 3 LOD probe + Fix 4 Medians + LGS1/2/4 + 5km Endurance)
#   2. convert_roadlab_wp.ps1 (Fix 1 DebugColor + CollisionGrid + verify_wp_grids_ue.py MapCheck)
#   3. run_roadlab_m30_benchmarks.py (Fix 2 LGS1 vs 2 vs 4 + Fix 3 LOD views + Fix 4 Median + 200/260 km/h)
param(
    [switch]$SkipBuild,
    [switch]$SkipConvert
)
$ErrorActionPreference = "Stop"
$LockScript = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\RoadLab_M30\logs"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

$Owner = "antigravity-m30"
& powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action acquire -Owner $Owner -Purpose "Phase M3.0 RoadLab build, WP convert, grid verify, and live benchmarks"
if ($LASTEXITCODE -ne 0) { throw "Could not acquire UNREAL_EXCLUSIVE.lock (exit=$LASTEXITCODE)" }

try {
    if (-not $SkipBuild) {
        Write-Output "=== [1/3] Building M3.0 RoadLab & 5km Endurance Maps in UE 5.3.2 ==="
        $logBuild = Join-Path $LogDir "setup_road_lab_m30_ue.log"
        $p = Start-Process -FilePath $Cmd -ArgumentList @(
            "`"$Proj`"",
            "-ExecutePythonScript=`"D:\uegame\amityhorror\WorldCompiler\setup_road_lab_m30_ue.py`"",
            "-unattended", "-nosplash", "-noxgeshadercompile", "-nop4",
            "-abslog=`"$logBuild`""
        ) -PassThru -NoNewWindow
        $null = $p.Handle
        & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action attach -Owner $Owner -UnrealPid $p.Id | Out-Null
        $p.WaitForExit()
        $p.Refresh()
        if ($p.ExitCode -ne 0) { throw "setup_road_lab_m30_ue.py failed (exit=$($p.ExitCode))" }
    } else {
        Write-Output "=== [1/3] Skipping build (-SkipBuild) ==="
    }

    if (-not $SkipConvert) {
        Write-Output "=== [2/3] Converting M3.0 Maps to World Partition & Verifying CollisionGrid (0 MapCheck Errors) ==="
        & "D:\uegame\amityhorror\WorldCompiler\convert_roadlab_wp.ps1" `
            -SkipLock -Owner $Owner `
            -MapNames @("Tricity_RoadLab_252m_M30_LGS1_Src", "Tricity_RoadLab_252m_M30_LGS2_Src", "Tricity_RoadLab_252m_M30_LGS4_Src", "Tricity_RoadLab_Endurance_252m_Src")
        if ($LASTEXITCODE -ne 0) { throw "convert_roadlab_wp.ps1 failed (exit=$LASTEXITCODE)" }
    } else {
        Write-Output "=== [2/3] Skipping WP convert (-SkipConvert) ==="
    }

    Write-Output "=== [3/3] Running Live 1080p RTX 4060 Benchmarks (LGS1/2/4, LOD Views, Medians, 200/260 km/h) ==="
    & $Py "D:\uegame\amityhorror\WorldCompiler\run_roadlab_m30_benchmarks.py" --skip-lock
    if ($LASTEXITCODE -ne 0) { throw "run_roadlab_m30_benchmarks.py failed (exit=$LASTEXITCODE)" }

    Write-Output "=== PHASE M3.0 LIVE VERIFICATION COMPLETE ==="
}
finally {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $LockScript -Action release -Owner $Owner | Out-Null
}

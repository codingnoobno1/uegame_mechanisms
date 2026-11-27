# Stage runner invoked by D:\uegame\UnrealJobQueue (worker already holds UNREAL_EXCLUSIVE.lock!)
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet("GameplayLab", "CorridorBuild", "CorridorWPOnly", "CorridorDrive")]
    [string]$Stage
)
$ErrorActionPreference = "Stop"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\M3_MasterPipeline\logs"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

function Run-UECmd([string[]]$ProcArgs, [string]$Tag) {
    $t0 = Get-Date
    $p = Start-Process -FilePath $Cmd -ArgumentList $ProcArgs -PassThru -NoNewWindow
    $null = $p.Handle
    $p.WaitForExit()
    $p.Refresh()
    $sec = ((Get-Date) - $t0).TotalSeconds
    "{0} exit={1} ({2:N1}s)" -f $Tag, $p.ExitCode, $sec
    if ($p.ExitCode -ne 0) { throw "$Tag failed (exit=$($p.ExitCode))" }
}

if ($Stage -eq "GameplayLab") {
    Run-UECmd @(
        "`"$Proj`"",
        "-ExecutePythonScript=`"D:\uegame\amityhorror\WorldCompiler\setup_gameplay_lab_ue.py`"",
        "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
        "-abslog=`"$(Join-Path $LogDir 'setup_gameplay_lab_v2.log')`""
    ) "G1/G2 GameplayLab Rebuild (Full-Scale RHD Sedan)"

    & $Py "D:\uegame\amityhorror\WorldCompiler\run_reflab_and_gameplaylab_captures.py" --skip-lock --only-gameplaylab
    if ($LASTEXITCODE -ne 0) { throw "GameplayLab capture failed" }
}
elseif ($Stage -eq "CorridorBuild") {
    Run-UECmd @(
        "`"$Proj`"",
        "-ExecutePythonScript=`"D:\uegame\amityhorror\WorldCompiler\setup_corridor_82a_sukhna_ue.py`"",
        "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile",
        "-abslog=`"$(Join-Path $LogDir 'setup_corridor_m35.log')`""
    ) "M3.5 Corridor UE Build"

    $global:LASTEXITCODE = 0
    & "D:\uegame\amityhorror\WorldCompiler\convert_corridor_wp.ps1" -SkipLock
    if (-not $?) { throw "convert_corridor_wp.ps1 failed" }
}
elseif ($Stage -eq "CorridorWPOnly") {
    $global:LASTEXITCODE = 0
    & "D:\uegame\amityhorror\WorldCompiler\convert_corridor_wp.ps1" -SkipLock
    if (-not $?) { throw "convert_corridor_wp.ps1 failed" }
}
elseif ($Stage -eq "CorridorDrive") {
    & $Py "D:\uegame\amityhorror\WorldCompiler\run_m35_corridor_drive_and_video.py" --skip-lock
    if ($LASTEXITCODE -ne 0) { throw "run_m35_corridor_drive_and_video.py failed" }
}

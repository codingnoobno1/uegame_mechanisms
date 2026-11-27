# M3.7 Unreal step runner (copy of m36/run_m36_ue.ps1): acquires D:\uegame\UNREAL_EXCLUSIVE.lock (waits while busy), runs one editor Python script,
# checks the DONE marker, releases the lock. Never touches another owner's process.
#   powershell -NoProfile -ExecutionPolicy Bypass -File run_m36_ue.ps1 -Script <py> -Label <name> -Done "<regex>" [-Timed] [-OutDir <dir>]
param([Parameter(Mandatory = $true)][string]$Script, [Parameter(Mandatory = $true)][string]$Label, [Parameter(Mandatory = $true)][string]$Done,
      [switch]$Timed, [string]$OutDir = "D:\uegame\amityhorror_build\M37", [int]$WaitMinutes = 180)
$ErrorActionPreference = "Stop"
$Root = "D:\uegame\amityhorror"; $Proj = "$Root\amityhorror.uproject"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Lock = "$Root\WorldCompiler\ows_arch\unreal_lock.ps1"; $LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
New-Item -ItemType Directory -Force $OutDir | Out-Null
$token = "claude-m37:{0}:{1}" -f $Label, ([guid]::NewGuid().ToString("N").Substring(0, 8))
$deadline = (Get-Date).AddMinutes($WaitMinutes)
while ($true) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $token -Purpose "M37 $Label" | Out-Null
    if ($LASTEXITCODE -eq 0) { Start-Sleep -Milliseconds 300; if ((Get-Content $LockFile -Raw | ConvertFrom-Json).owner -eq $token) { break } }
    if ((Get-Date) -gt $deadline) { throw "Unreal lock busy after $WaitMinutes min" }
    Start-Sleep -Seconds 5
}
try {
    $busy = Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' or Name='UnrealEditor-Cmd.exe'"
    if ($busy) { throw "another Unreal process is running (PID $($busy.ProcessId -join ',')); not starting" }
    $log = Join-Path $OutDir "$Label.log"
    $py = $Script.Replace('\', '/')
    $a = @("`"$Proj`"", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-NoAmityStartMenu", "-abslog=`"$log`"")
    if ($Timed) { $a += "-ExecCmds=`"py $py`"" } else { $a += "-ExecutePythonScript=`"$py`"" }
    $p = Start-Process -FilePath $Cmd -ArgumentList $a -PassThru -NoNewWindow
    $null = $p.Handle; $p.WaitForExit(); $p.Refresh()
    $ok = Select-String -Path $log -Pattern $Done -Quiet
    $err = Select-String -Path $log -Pattern "LogPython: Error|Assertion failed|Fatal error" | Select-Object -First 3
    "[$Label] exit=$($p.ExitCode) done=$ok"
    if ($err) { $err | ForEach-Object { "   " + $_.Line.Substring(0, [Math]::Min(300, $_.Line.Length)) } }
    if (-not $ok) { throw "[$Label] DONE marker not found (see $log)" }
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner $token | Out-Null }

# Phase 3A runtime test runner (one real -game session per call; never runs while another Unreal process is active).
#   powershell -ExecutionPolicy Bypass -File WorldCompiler\ows_arch\run_ows_test.ps1 -Map /Game/Tricity_UT/OWS_Phase3A/Maps/X -Spec <spec.json> -Label views [-Trace] [-OnFoot]
param(
    [Parameter(Mandatory = $true)][string]$Map,
    [Parameter(Mandatory = $true)][string]$Spec,
    [Parameter(Mandatory = $true)][string]$Label,
    [string]$Res = "1920x1080",
    [switch]$Trace,
    [switch]$OnFoot,
    [int]$TimeoutS = 1500,
    [string]$Exec = "",
    [string]$ExtraArgs = ""          # extra engine args, e.g. "-TricityPortalDiag=D:/.../diag"
)
$ErrorActionPreference = "Stop"
$busy = Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' or Name='UnrealEditor-Cmd.exe'"
if ($busy) { throw "Another Unreal process is running (PID $($busy.ProcessId -join ',')); refusing to start a concurrent session." }
$Project = "D:\uegame\amityhorror\amityhorror.uproject"
$Editor = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe"
$RunDir = Split-Path -Parent $Spec
$log = Join-Path $RunDir "game_$Label.log"
$ResX, $ResY = $Res.Split("x")
$a = @("`"$Project`"", $Map, "-game", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-NoAmityStartMenu", "-TricityDriveTest=$($Spec.Replace('\','/'))",
       "-unattended", "-nosplash", "-noxgeshadercompile", "-nosound", "-log", "-abslog=`"$log`"", "-ExecCmds=`"r.VSync 0, t.MaxFPS 0$(if ($Exec) { ', ' + $Exec })`"")
if ($OnFoot) { $a += "-TricityStartOnFoot" }
if ($ExtraArgs) { $a += $ExtraArgs.Split(" ", [System.StringSplitOptions]::RemoveEmptyEntries) }
if ($Trace) { $a += "-trace=cpu,gpu,frame,bookmark,loadtime,file"; $a += "-tracefile=`"$(Join-Path $RunDir "$Label.utrace")`"" }
$snap = Get-CimInstance Win32_Process | Where-Object { $_.Name -match 'msedge|chrome|EpicGamesLauncher|Antigravity' } | Measure-Object -Property WorkingSetSize -Sum
"desktop_apps_ws_mb=$([int]($snap.Sum/1MB)) available_mb=$((Get-Counter '\Memory\Available MBytes').CounterSamples.CookedValue)" | Out-File -Encoding utf8 (Join-Path $RunDir "env_$Label.txt")
$t0 = Get-Date
$p = Start-Process -FilePath $Editor -ArgumentList $a -PassThru
$raw = $null
$doneAt = $null
while (-not $p.HasExited) {
    Start-Sleep -Seconds 5
    $cands = Get-ChildItem -Recurse -Filter raw_results.json $RunDir -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $t0 }
    foreach ($c in $cands) {
        $txt = $null
        try { $txt = Get-Content $c.FullName -Raw -ErrorAction Stop } catch { continue }     # the game may be writing it right now; retry next poll
        if ($txt -match '"complete":\s*true') { if (-not $doneAt) { $doneAt = Get-Date; $raw = $c.FullName } }
    }
    if (($doneAt -and ((Get-Date) - $doneAt).TotalSeconds -gt 40) -or ((Get-Date) - $t0).TotalSeconds -gt $TimeoutS) {
        Stop-Process -Id $p.Id -Force
        Write-Warning "[$Label] stopped PID $($p.Id) ($(if ($doneAt) {'shutdown hang after results'} else {'timeout'}))"
        break
    }
}
"[$Label] finished after {0:N0} s; results: {1}" -f ((Get-Date) - $t0).TotalSeconds, $raw
if (-not $raw) {
    # no complete raw_results.json written after launch: the session failed (e.g. a module failed to load) - never reuse old results
    if (Test-Path $log) { Select-String -Path $log -Pattern "Error:|failed to load|Fatal" | Select-Object -First 3 | ForEach-Object { "    " + $_.Line.Substring(0, [Math]::Min(220, $_.Line.Length)) } }
    exit 2
}

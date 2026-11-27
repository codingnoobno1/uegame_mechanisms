# Run Phase 3A batches sequentially under the shared exclusive Unreal lock (headless UnrealEditor-Cmd).
#   powershell -ExecutionPolicy Bypass -File run_batches.ps1 -Batches "rep6:STAGE=1","con4:STAGE=1"
#   powershell -ExecutionPolicy Bypass -File run_batches.ps1 -Batches "validate:STAGE_RUN_ID=<id>;PROMOTE=1"
# One run id per invocation (env OWS_RUN_ID, printed first). A batch counts only if its process exited 0 and its report carries
# this run id, a start time after launch and a finish time; otherwise it is FAILED or STALE and the chain stops.
param([Parameter(Mandatory = $true)][string[]]$Batches, [int]$TimeoutMinPerBatch = 40, [string]$RunId = "")
$ErrorActionPreference = "Stop"
$Batches = @(($Batches -join ",").Split(",") | ForEach-Object { $_.Trim() } | Where-Object { $_ })   # -File joins arrays into one string
if (-not $RunId) { $RunId = "ows-" + (Get-Date -Format "yyyyMMdd-HHmmss") }
"RUN_ID=$RunId"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Lock = Join-Path $Here "unreal_lock.ps1"
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$Out = "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A\batches"
New-Item -ItemType Directory -Force $Out | Out-Null
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose ("batches " + ($Batches -join ' ') + " run $RunId")
if ($LASTEXITCODE -ne 0) { throw "Unreal lock busy; not launching." }
$allOk = $true
try {
    foreach ($spec in $Batches) {
        $name, $envs = $spec.Split(":", 2)
        foreach ($k in "FORCE", "SEED", "DEST", "STAGE", "PROMOTE", "STAGE_RUN_ID", "LODMODE", "MAP_ONLY", "VALIDATE_BATCHES", "ONLY_ID", "FURNITURE_PKG", "EXTERIOR_ONLY", "INT_LIGHT", "HLOD_PKG", "WP_MAP") { Set-Item -Path "env:OWS_$k" -Value "" }
        $env:OWS_BATCH = $name; $env:OWS_RUN_ID = $RunId
        if ($envs) { foreach ($kv in $envs.Split(";")) { $k, $v = $kv.Split("=", 2); Set-Item -Path "env:OWS_$k" -Value $v } }
        $log = Join-Path $Out ("{0}_{1}_{2}.log" -f $name, $RunId, (Get-Date -Format "HHmmss"))
        $rep = Join-Path $Out "${name}_report.json"
        $t0 = Get-Date
        $t0utc = $t0.ToUniversalTime()
        $p = Start-Process -FilePath $Cmd -ArgumentList @("`"$Proj`"", "-ExecutePythonScript=`"D:/uegame/amityhorror/WorldCompiler/ows_arch/ows_batch_ue.py`"",
              "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-abslog=`"$log`"") -PassThru -NoNewWindow
        $null = $p.Handle                                   # keeps the handle so ExitCode is available after exit
        & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action attach -UnrealPid $p.Id | Out-Null
        $peak = 0
        while (-not $p.HasExited) {
            Start-Sleep -Seconds 10
            try { $pp = Get-Process -Id $p.Id -ErrorAction Stop; $peak = [Math]::Max($peak, [int]($pp.PrivateMemorySize64 / 1MB)) } catch {}
            if (((Get-Date) - $t0).TotalMinutes -gt $TimeoutMinPerBatch) {
                $hb = Join-Path $Out "heartbeat.json"
                $age = if (Test-Path $hb) { ((Get-Date) - (Get-Item $hb).LastWriteTime).TotalMinutes } else { 999 }
                if ($age -gt 5) { Write-Warning "[$name] no heartbeat for $([int]$age) min after timeout; stopping PID $($p.Id)"; Stop-Process -Id $p.Id -Force; break }
            }
        }
        $p.WaitForExit()
        $code = $p.ExitCode
        $r = if (Test-Path $rep) { Get-Content $rep -Raw | ConvertFrom-Json } else { $null }
        $verdict = "OK"
        if ($null -eq $r) { $verdict = "FAILED(no report)" }
        elseif ($r.run_id -ne $RunId) { $verdict = "STALE(report run_id=$($r.run_id))" }
        elseif (-not $r.finished_utc -or ([datetime]::Parse($r.started_utc).ToUniversalTime() -lt $t0utc.AddSeconds(-5))) { $verdict = "STALE(report times)" }
        elseif ($code -ne 0) { $verdict = "FAILED(exit $code)" }
        elseif ($r.status -ne "ok") { $verdict = "FAILED(status $($r.status))" }
        "[{0}] verdict={1} exit={2} wall={3:N0}s peak_private_mb={4} status={5} built={6} skipped={7} errors={8} log={9}" -f $name, $verdict, $code,
            ((Get-Date) - $t0).TotalSeconds, $peak, $r.status, $r.built, $r.skipped, ($r.errors | Measure-Object).Count, (Split-Path -Leaf $log)
        if ($verdict -ne "OK") {
            $allOk = $false
            if (Test-Path $log) { Select-String -Path $log -Pattern "Error:|failed to load|Traceback|\[OWS3A\] FAILED|\[OWSBATCH\] FAILED" | Select-Object -First 5 | ForEach-Object { "    " + $_.Line.Substring(0, [Math]::Min(220, $_.Line.Length)) } }
            "chain stopped after [$name]"
            break
        }
    }
} finally {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows"
}
if (-not $allOk) { exit 1 }

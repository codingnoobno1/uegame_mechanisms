# Exclusive Unreal execution lock shared by all agents (Claude OWS, Antigravity) on this machine.
# Lock file: D:\uegame\UNREAL_EXCLUSIVE.lock  (JSON: owner, pid, purpose, started_utc, host_process_cmd)
#   powershell -File unreal_lock.ps1 -Action status
#   powershell -File unreal_lock.ps1 -Action acquire -Owner "claude-ows" -Purpose "batch rep6"   -> exit 0 = acquired, 2 = busy
#   powershell -File unreal_lock.ps1 -Action attach  -UnrealPid 1234       (record the Unreal PID after launch)
#   powershell -File unreal_lock.ps1 -Action release -Owner "claude-ows"
# Rules: acquire BEFORE launching any UnrealEditor / UnrealEditor-Cmd; a lock whose recorded Unreal PID is dead (or that
# has no PID after 10 min) is stale and may be taken over; never kill another owner's Unreal process.
param(
    [ValidateSet("status", "acquire", "attach", "release")][string]$Action = "status",
    [string]$Owner = "",
    [string]$Purpose = "",
    [int]$UnrealPid = 0
)
$Lock = "D:\uegame\UNREAL_EXCLUSIVE.lock"
function Read-Lock { if (Test-Path $Lock) { Get-Content $Lock -Raw | ConvertFrom-Json } else { $null } }
function Get-Unreal { Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' or Name='UnrealEditor-Cmd.exe'" | Select-Object ProcessId, CreationDate, CommandLine }
function Test-Stale($l) {
    if (-not $l) { return $true }
    if ($l.pid -gt 0) { return -not (Get-Process -Id $l.pid -ErrorAction SilentlyContinue) }
    return ((Get-Date).ToUniversalTime() - [datetime]$l.started_utc).TotalMinutes -gt 10
}
switch ($Action) {
    "status" {
        $l = Read-Lock
        [pscustomobject]@{ lock = $l; stale = (Test-Stale $l); running_unreal = @(Get-Unreal) } | ConvertTo-Json -Depth 4
    }
    "acquire" {
        $l = Read-Lock
        $running = @(Get-Unreal)
        if (($l -and -not (Test-Stale $l) -and $l.owner -ne $Owner) -or ($running.Count -gt 0 -and (-not $l -or $l.owner -ne $Owner))) {
            Write-Output ("BUSY lock={0} running_unreal={1}" -f ($l | ConvertTo-Json -Compress), (($running | ForEach-Object { $_.ProcessId }) -join ','))
            exit 2
        }
        [pscustomobject]@{ owner = $Owner; pid = 0; purpose = $Purpose; started_utc = (Get-Date).ToUniversalTime().ToString("o") } | ConvertTo-Json | Set-Content -Encoding utf8 $Lock
        Write-Output "ACQUIRED $Owner"
        exit 0
    }
    "attach" {
        $l = Read-Lock
        if ($l) { $l.pid = $UnrealPid; $l | ConvertTo-Json | Set-Content -Encoding utf8 $Lock }
    }
    "release" {
        $l = Read-Lock
        if ($l -and $l.owner -eq $Owner) { Remove-Item $Lock; Write-Output "RELEASED $Owner" } else { Write-Output "NOT-OWNER (lock owner: $($l.owner))" }
    }
}

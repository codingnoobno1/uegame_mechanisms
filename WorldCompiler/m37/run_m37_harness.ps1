# M3.7 harness runner (copy of m36/run_m36_harness.ps1; NOT run without the user OK): acquires the Unreal lock, runs one TricityDriveTest session (drives | video | views) on a map, releases.
#   powershell -NoProfile -ExecutionPolicy Bypass -File run_m36_harness.ps1 -Kind drives -Map /Game/... -Label pilot_drives [-Trace] [-Exec "..."]
param([Parameter(Mandatory = $true)][ValidateSet("drives", "perf")][string]$Kind, [Parameter(Mandatory = $true)][string]$Map,
      [Parameter(Mandatory = $true)][string]$Label, [switch]$Trace, [string]$Exec = "", [int]$WaitMinutes = 180)
$ErrorActionPreference = "Stop"
$Root = "D:\uegame\amityhorror"; $Lock = "$Root\WorldCompiler\ows_arch\unreal_lock.ps1"; $LockFile = "D:\uegame\UNREAL_EXCLUSIVE.lock"
$d = "D:\uegame\amityhorror_build\M37\harness\$Label"
New-Item -ItemType Directory -Force $d | Out-Null
& python -I "$Root\WorldCompiler\m37\m37_drive_spec.py" $d $Kind | Out-File -Encoding utf8 "$d\spec_summary.json"
if ($LASTEXITCODE -ne 0) { throw "spec generation failed" }
$token = "claude-m37:harness_{0}:{1}" -f $Label, ([guid]::NewGuid().ToString("N").Substring(0, 8))
$deadline = (Get-Date).AddMinutes($WaitMinutes)
while ($true) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner $token -Purpose "M37 harness $Label" | Out-Null
    if ($LASTEXITCODE -eq 0) { Start-Sleep -Milliseconds 300; if ((Get-Content $LockFile -Raw | ConvertFrom-Json).owner -eq $token) { break } }
    if ((Get-Date) -gt $deadline) { throw "Unreal lock busy after $WaitMinutes min" }
    Start-Sleep -Seconds 5
}
try {
    $hx = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "$Root\WorldCompiler\ows_arch\run_ows_test.ps1", "-Map", $Map, "-Spec", "$d\spec.json", "-Label", $Label, "-TimeoutS", "2400")
    if ($Trace) { $hx += "-Trace" }
    if ($Exec) { $hx += @("-Exec", "`"$Exec`"") }
    & powershell @hx
    "harness exit=$LASTEXITCODE dir=$d"
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner $token | Out-Null }

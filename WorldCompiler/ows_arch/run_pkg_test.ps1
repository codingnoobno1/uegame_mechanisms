# Run a UTricityDriveTestSubsystem spec (views / walk / drive) in a PACKAGED build (Shipping or Development), e.g. an installed release.
#   run_pkg_test.ps1 -Package D:\...\Installed\B1_pristine -Spec <spec.json> -Label views_B1 [-Map /Game/...] [-OnFoot] [-Extra "..."]
# Waits for raw_results.json with "complete": true under the spec's out_dir, samples process memory, closes only its own process.
param(
    [Parameter(Mandatory = $true)][string]$Package,
    [Parameter(Mandatory = $true)][string]$Spec,
    [Parameter(Mandatory = $true)][string]$Label,
    [string]$Map = "/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_Lab",
    [switch]$OnFoot,
    [string]$Extra = "",
    [int]$TimeoutS = 600
)
$ErrorActionPreference = "Stop"
$exe = Get-ChildItem "$Package\amityhorror\Binaries\Win64" -Filter "amityhorror*.exe" | Select-Object -First 1
$out = (Get-Content $Spec -Raw | ConvertFrom-Json).out_dir
New-Item -ItemType Directory -Force $out | Out-Null
$a = @("-windowed", "-ResX=1920", "-ResY=1080", "-nosplash", "-NoAmityStartMenu", "-TricityStartMap=$Map", "-TricityDriveTest=$($Spec.Replace('\','/'))")
if ($OnFoot) { $a += "-TricityStartOnFoot" }
if ($Extra) { $a += $Extra }
$Lock = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "packaged test $Label"
if ($LASTEXITCODE -ne 0) { throw "lock busy" }
$mem = @(); $raw = $null; $doneAt = $null
try {
    $t0 = Get-Date
    $p = Start-Process $exe.FullName -ArgumentList $a -PassThru
    while (-not $p.HasExited) {
        Start-Sleep -Seconds 2
        $p.Refresh()
        $mem += [pscustomobject]@{ t_s = [int]((Get-Date) - $t0).TotalSeconds; working_set_mb = [int]($p.WorkingSet64 / 1MB); private_mb = [int]($p.PrivateMemorySize64 / 1MB) }
        $c = Get-ChildItem -Recurse -Filter raw_results.json $out -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $t0 } | Select-Object -First 1
        if ($c -and -not $doneAt) { try { if ((Get-Content $c.FullName -Raw -ErrorAction Stop) -match '"complete":\s*true') { $doneAt = Get-Date; $raw = $c.FullName } } catch {} }
        if (($doneAt -and ((Get-Date) - $doneAt).TotalSeconds -gt 8) -or ((Get-Date) - $t0).TotalSeconds -gt $TimeoutS) { Stop-Process -Id $p.Id -Force; break }
    }
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
$mem | Export-Csv -NoTypeInformation (Join-Path $out "memory_$Label.csv")
"[$Label] {0:N0} s, results: {1}, peak WS {2} MB" -f ((Get-Date) - $t0).TotalSeconds, $raw, (($mem | Measure-Object working_set_mb -Maximum).Maximum)
if (-not $raw) { exit 2 }

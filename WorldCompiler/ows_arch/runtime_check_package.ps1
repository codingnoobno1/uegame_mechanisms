# Launch a packaged (Shipping) build, take timed window screenshots, sample process memory, then close only this process.
# Shipping writes no log file, so evidence = screenshots + memory samples + process liveness (+ any game-exported results).
#   runtime_check_package.ps1 -Package D:\...\B1\Windows -Tag B1_lab -Map /Game/Tricity_UT/OWS_Phase3A/Maps/EOW_Lab [-NoMenu] [-Shots 8,20,40] [-Extra "..."]
param(
    [Parameter(Mandatory = $true)][string]$Package,
    [Parameter(Mandatory = $true)][string]$Tag,
    [string]$Map = "",
    [switch]$NoMenu,
    [string]$Shots = "10,25,40",
    [string]$Extra = "",
    [string]$EvDir = "D:\uegame\amityhorror_build\ShippingEvidence\runtime"
)
$ErrorActionPreference = "Stop"
$exe = Get-ChildItem "$Package\amityhorror\Binaries\Win64" -Filter "amityhorror*.exe" | Select-Object -First 1
if (-not $exe) { throw "no game exe under $Package" }
New-Item -ItemType Directory -Force $EvDir | Out-Null
$Lock = "D:\uegame\amityhorror\WorldCompiler\ows_arch\unreal_lock.ps1"
Add-Type -AssemblyName System.Drawing
if (-not ("Win" -as [type])) {
    Add-Type @"
using System; using System.Runtime.InteropServices;
public static class Win { [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f); }
"@
}
function Shot($p, $file) {
    $p.Refresh(); $h = $p.MainWindowHandle; if ($h -eq [IntPtr]::Zero) { return $false }
    $r = New-Object Win+RECT; [void][Win]::GetWindowRect($h, [ref]$r)
    $bmp = New-Object System.Drawing.Bitmap ([Math]::Max(1, $r.R - $r.L)), ([Math]::Max(1, $r.B - $r.T))
    $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc(); [void][Win]::PrintWindow($h, $dc, 2); $g.ReleaseHdc($dc)
    $bmp.Save($file, [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose(); return $true
}
$args2 = @("-windowed", "-ResX=1600", "-ResY=900", "-nosplash")
if ($Map) { $args2 += "-TricityStartMap=$Map" }
if ($NoMenu) { $args2 += "-NoAmityStartMenu" }
if ($Extra) { $args2 += $Extra }
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "packaged runtime check $Tag"
if ($LASTEXITCODE -ne 0) { throw "lock busy" }
$mem = @(); $shotsTaken = @()
try {
    $t0 = Get-Date
    $p = Start-Process $exe.FullName -ArgumentList $args2 -PassThru
    $ShotList = @($Shots -split "," | ForEach-Object { [int]$_ }); $end = ($ShotList | Measure-Object -Maximum).Maximum + 2
    while (((Get-Date) - $t0).TotalSeconds -lt $end -and -not $p.HasExited) {
        Start-Sleep -Seconds 1
        $s = [int]((Get-Date) - $t0).TotalSeconds
        $p.Refresh()
        $mem += [pscustomobject]@{ t_s = $s; working_set_mb = [int]($p.WorkingSet64 / 1MB); private_mb = [int]($p.PrivateMemorySize64 / 1MB) }
        foreach ($k in $ShotList) { if ($s -ge $k -and -not ($shotsTaken -contains $k)) { if (Shot $p "$EvDir\${Tag}_t$k.png") { $shotsTaken += $k } } }
    }
    $alive = -not $p.HasExited
    if ($alive) { Stop-Process -Id $p.Id -Force }
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
$mem | Export-Csv -NoTypeInformation "$EvDir\${Tag}_memory.csv"
$res = [pscustomobject]@{ tag = $Tag; exe = $exe.FullName; args = ($args2 -join " "); alive_until_end = $alive; exit_code = $(if ($alive) { $null } else { $p.ExitCode });
    screenshots = $shotsTaken; peak_working_set_mb = ($mem | Measure-Object working_set_mb -Maximum).Maximum; final_private_mb = ($mem | Select-Object -Last 1).private_mb }
$res | ConvertTo-Json | Set-Content "$EvDir\${Tag}_result.json"
$res

# Runtime check for canonicalized shader archives (doc 19 cook-noise fix).
# Builds a loose-file test build from the EOW demo: the staged Development exe/DLLs (Staged_v4, its pak holds only config/Slate)
# + the cooked lab content, optionally canonicalizes the project shader archives, launches EOW_Lab, screenshots, closes its own
# process and summarizes LogShaderLibrary / shader errors. Never touches the project's Binaries or Saved\Cooked.
param([switch]$Canonical, [int]$Seconds = 45, [string]$Tag = "", [string]$UrlOptions = "")
$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "D:\uegame\amityhorror\WorldCompiler\.venv\Scripts\python.exe"
$Root = "D:\uegame\amityhorror_build\EOW_Demo"
$Dst = "$Root\RuntimeCheck\Windows"
$Lock = Join-Path $Here "unreal_lock.ps1"
if (-not $Tag) { $Tag = if ($Canonical) { "canonical" } else { "original" } }
New-Item -ItemType Directory -Force $Dst, "$Root\evidence" | Out-Null
robocopy "$Root\Staged_v4\Windows" $Dst /E /XF *.pdb /NFL /NDL /NJH /NJS /NP | Out-Null
robocopy "$Root\Cooked\amityhorror" "$Dst\amityhorror" /E /XD Metadata /NFL /NDL /NJH /NJS /NP | Out-Null
robocopy "$Root\Cooked\Engine" "$Dst\Engine" /E /XD Metadata /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy failed ($LASTEXITCODE)" }
# With a pak mounted the runtime did not read the loose cooked files (Global shader library "missing", first run 2026-11-26),
# so unpack the staged pak (config, plugin descriptors, Slate) and run fully loose, like the user's cooked game.
$pak = "$Dst\amityhorror\Content\Paks\amityhorror-Windows_0_P.pak"
if (Test-Path $pak) {
    & "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealPak.exe" $pak -Extract $Dst | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "pak extract failed" }
    Remove-Item $pak
}
if ($Canonical) { & $Py (Join-Path $Here "shader_archive_tool.py") canonicalize "$Dst\amityhorror\Content"; if ($LASTEXITCODE -ne 0) { throw "canonicalize failed" } }
$logDir = "$Dst\amityhorror\Saved\Logs"
if (Test-Path "$logDir\amityhorror.log") { Remove-Item "$logDir\amityhorror.log" }
& powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action acquire -Owner "claude-ows" -Purpose "shader archive runtime check $Tag"
if ($LASTEXITCODE -ne 0) { throw "lock busy" }
try {
    $exe = "$Dst\amityhorror\Binaries\Win64\amityhorror.exe"
    $p = Start-Process $exe -ArgumentList "/Game/Tricity_UT/OWS_Phase3A/Maps/EOW_Lab$UrlOptions -NoAmityStartMenu -windowed -ResX=1280 -ResY=720 -nosplash -unattended" -PassThru
    Start-Sleep -Seconds $Seconds
    # capture the game window itself (PrintWindow, PW_RENDERFULLCONTENT) so other windows/dialogs on top don't matter
    Add-Type -AssemblyName System.Drawing
    Add-Type @"
using System; using System.Runtime.InteropServices;
public static class Win { [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f); }
"@
    $p.Refresh(); $h = $p.MainWindowHandle; $r = New-Object Win+RECT; [void][Win]::GetWindowRect($h, [ref]$r)
    $bmp = New-Object System.Drawing.Bitmap ([Math]::Max(1, $r.R - $r.L)), ([Math]::Max(1, $r.B - $r.T))
    $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc(); [void][Win]::PrintWindow($h, $dc, 2); $g.ReleaseHdc($dc)
    $bmp.Save("$Root\evidence\runtime_$Tag.png", [System.Drawing.Imaging.ImageFormat]::Png)
    $alive = -not $p.HasExited
    if ($alive) { Stop-Process -Id $p.Id -Force }
} finally { & powershell -NoProfile -ExecutionPolicy Bypass -File $Lock -Action release -Owner "claude-ows" }
Start-Sleep -Seconds 2
$log = "$logDir\amityhorror.log"
Copy-Item $log "$Root\evidence\runtime_$Tag.log" -Force
"alive after ${Seconds}s: $alive"
Select-String -Path $log -Pattern "LogShaderLibrary|LogShaders: Error|Missing shader|ShaderMap.*not found|Fatal error|LogWorld: Bringing World|LoadMap" | ForEach-Object { $_.Line } | Select-Object -First 40
"errors:"; (Select-String -Path $log -Pattern "Error:" | Group-Object { ($_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '') -replace '\d+', '#' } | Sort-Object Count -Descending | Select-Object Count, Name -First 15 | Format-Table -AutoSize | Out-String -Width 220)

# FreeRoam package key smoke test: swap the freshly built game exe into the package, launch at Amity, press M / I / L with
# real keyboard events, screenshot each state, then close. Output: <OutDir>\*.png + game log.
param([string]$Pkg = "D:\uegame\amityhorror_build\FreeRoam_Arcade_Win64_v3\Windows",
      [string]$OutDir = "D:\uegame\amityhorror_build\FreeRoam\keys_test_$(Get-Date -Format yyyyMMdd_HHmmss)")
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force $OutDir | Out-Null
$bin = "$Pkg\amityhorror\Binaries\Win64"; $src = "D:\uegame\amityhorror\Binaries\Win64"
while (Get-Process amityhorror -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$Pkg\*" }) { Start-Sleep 5 }
Start-Sleep 3
if ((Get-FileHash "$bin\amityhorror.exe").Hash -ne (Get-FileHash "$src\amityhorror.exe").Hash) {
    $bak = "$Pkg\..\_exe_backup_$(Get-Date -Format yyyyMMdd_HHmmss)"; New-Item -ItemType Directory -Force $bak | Out-Null
    Copy-Item "$bin\amityhorror.exe", "$bin\amityhorror.pdb" $bak -Force
    Copy-Item "$src\amityhorror.exe", "$src\amityhorror.pdb" $bin -Force
    "exe swapped (backup $bak)"
}
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
}
"@
function Shot($name) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp); $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $bmp.Save("$OutDir\$name.png", [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()
}
function Key($vk, $p) {
    [W]::SetForegroundWindow($p.MainWindowHandle) | Out-Null; Start-Sleep -Milliseconds 300
    $sc = [byte][W]::MapVirtualKey($vk, 0)
    [W]::keybd_event([byte]$vk, $sc, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 120; [W]::keybd_event([byte]$vk, $sc, 2, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 1500
}
$log = "$OutDir\game.log"
$g = Start-Process -FilePath "$Pkg\amityhorror\Binaries\Win64\amityhorror.exe" -PassThru -ArgumentList @("amityhorror",
    "-TricityStartMap=/Game/Tricity_UT/Gameplay/LV_Tricity_FreeRoam_Arcade", "-TricityM35Start=Amity82A",
    "-windowed", "-ResX=1920", "-ResY=1080", "-log", "-abslog=`"$log`"")
for ($i = 0; $i -lt 90 -and -not ((Test-Path $log) -and (Select-String -Path $log -Pattern "vehicle input context" -Quiet)); $i++) { Start-Sleep 2 }
Start-Sleep 12; $g.Refresh()
Shot "00_menu"; Key 0x1B $g; Start-Sleep 2; Shot "01_start"
Key 0x4D $g; Shot "02_after_M"          # M  -> full-screen map
Key 0x4D $g; Shot "03_after_M_close"
Key 0x49 $g; Shot "04_after_I"          # I  -> inventory
Key 0x49 $g; Shot "05_after_I_close"
Key 0x4C $g; Shot "06_after_L"          # L  -> headlights
Key 0x4D $g; Shot "07_map_again"; Key 0x1B $g; Shot "08_after_esc"
Stop-Process -Id $g.Id -Force -ErrorAction SilentlyContinue
"done: $OutDir"
Select-String -Path $log -Pattern "\[TricityArrival\] (headlights|vehicle input|start )" | ForEach-Object Line




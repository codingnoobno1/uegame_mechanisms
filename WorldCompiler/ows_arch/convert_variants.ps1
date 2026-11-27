# Convert the isolated pilot grid-variant sources to World Partition with the engine's own commandlet (UE 5.3).
# 1) -GenerateIni on OWS_Pilot_G256 (report only) -> template ini; 2) write per-variant grid ini next to each source umap;
# 3) convert each with -ConversionSuffix (sources kept). Never touches maps outside /Game/Tricity_UT/OWS_Phase3A.
$ErrorActionPreference = "Stop"
$busy = Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' or Name='UnrealEditor-Cmd.exe'"
if ($busy) { throw "Another Unreal process is running; refusing." }
$Cmd = "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj = "D:\uegame\amityhorror\amityhorror.uproject"
$MapDir = "D:\uegame\amityhorror\Content\Tricity_UT\OWS_Phase3A\Maps"
$LogDir = "D:\uegame\amityhorror\Saved\TricityCaptures\OWS_Phase3A"
$Variants = [ordered]@{
    OWS_Pilot_G256  = @(@{Name = "MainGrid"; Cell = 25600; Range = 76800; Block = "False" })
    OWS_Pilot_G128  = @(@{Name = "MainGrid"; Cell = 12800; Range = 38400; Block = "False" })
    OWS_Pilot_G128T = @(@{Name = "MainGrid"; Cell = 12800; Range = 38400; Block = "False" }, @{Name = "TerrainGrid"; Cell = 25600; Range = 76800; Block = "True" })
}
function Invoke-Convert($name, [string[]]$extra) {
    $log = Join-Path $LogDir "convert_$name$($extra -join '').log"
    $args = @("`"$Proj`"", "/Game/Tricity_UT/OWS_Phase3A/Maps/$name", "-run=WorldPartitionConvertCommandlet", "-AllowCommandletRendering",
              "-SCCProvider=None", "-unattended", "-nosplash", "-nop4", "-noxgeshadercompile", "-abslog=`"$log`"") + $extra
    $t0 = Get-Date
    $p = Start-Process -FilePath $Cmd -ArgumentList $args -PassThru -Wait -NoNewWindow
    "{0} {1} exit={2} {3:N0}s" -f $name, ($extra -join ' '), $p.ExitCode, ((Get-Date) - $t0).TotalSeconds
    Select-String -Path $log -Pattern "CONVERSION COMPLETED|Generated ini|Error:" | Select-Object -Last 5 | ForEach-Object { "   " + $_.Line.Substring(0, [Math]::Min(220, $_.Line.Length)) }
}
# 1) template ini
$tmplIni = Join-Path $MapDir "OWS_Pilot_G256.ini"
if (-not (Test-Path $tmplIni)) { Invoke-Convert "OWS_Pilot_G256" @("-GenerateIni") }
$tmpl = Get-Content $tmplIni
# 2) per-variant ini: replace Grids lines in the runtime-hash section
foreach ($v in $Variants.Keys) {
    $lines = @()
    $inHash = $false
    foreach ($l in $tmpl) {
        if ($l -match '^\[') { $inHash = $l -match 'WorldPartitionRuntimeSpatialHash' }
        if ($inHash -and $l -match '^[+-]?Grids=') { continue }
        $lines += $l
        if ($inHash -and $l -match '^\[') {
            foreach ($g in $Variants[$v]) {
                $lines += "+Grids=(GridName=`"$($g.Name)`",CellSize=$($g.Cell),LoadingRange=$($g.Range).000000,bBlockOnSlowStreaming=$($g.Block),Origin=(X=0.000000,Y=0.000000),Priority=0,DebugColor=(R=0.000000,G=1.000000,B=0.000000,A=1.000000))"
            }
        }
    }
    $lines | Set-Content -Encoding ascii (Join-Path $MapDir "$v.ini")
}
# 3) convert
foreach ($v in $Variants.Keys) { Invoke-Convert $v @("-ConversionSuffix") }
Get-ChildItem $MapDir | Select-Object Name, Length | Format-Table -AutoSize

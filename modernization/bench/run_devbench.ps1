<#
  Runs Game.exe -DEVBENCH inside an isolated scratch directory on the private desktop and writes
  the generated DEVBENCH_REPORT.TXT into bench results. Must be invoked via run_isolated.ps1 -Kind script.
#>
param(
    [string]$Exe = '',
    [string]$Label = 'devbench',
    [int]$TimeoutSec = 120,
    [string]$ScratchDir = 'C:\Westwood\_scratch_iso\DEVBENCH',
    [string]$OutDir = ''
)
$ErrorActionPreference = 'Stop'
$BenchDir = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $BenchDir 'isolation.ps1')
. (Join-Path $BenchDir '..\paths.ps1')
Assert-IsolatedDesktop

if (-not $Exe) { throw 'Exe is required' }
$Exe = (Resolve-Path $Exe).Path
$DataDir = (Resolve-Path $SunGame).Path.TrimEnd('\')
$resRoot = if ($env:SUN_ISO_RESULTS) { $env:SUN_ISO_RESULTS } else { Join-Path $BenchDir 'results' }
if (-not $OutDir) { $OutDir = $resRoot }
New-Item -ItemType Directory -Force -Path $ScratchDir, $OutDir | Out-Null
$ScratchFull = (Resolve-Path $ScratchDir).Path.TrimEnd('\')
if ($ScratchFull -ieq $DataDir) { throw 'ScratchDir must not be the install folder' }

$RunExe = Join-Path $ScratchFull 'Game_devbench.exe'
Copy-Item $Exe $RunExe -Force
$exeDir = Split-Path -Parent $Exe
foreach ($d in @($exeDir, $DataDir)) {
    Get-ChildItem $d -Filter '*.dll' -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike '* (*' } |
        ForEach-Object { Copy-Item $_.FullName (Join-Path $ScratchFull $_.Name) -Force }
}

$SunIni = Join-Path $ScratchFull 'SUN.INI'
Copy-Item (Join-Path $DataDir 'SUN.INI') $SunIni -Force
Set-DiscordOffInIni -IniPath $SunIni

$debugDir = Join-Path $ScratchFull 'Debug'
New-Item -ItemType Directory -Force -Path $debugDir | Out-Null

Write-Host "[$Label] running -DEVBENCH in $ScratchFull"
$proc = Start-Process -FilePath $RunExe -ArgumentList @('-DEVBENCH', '-MULTIINSTANCE') -WorkingDirectory $ScratchFull -PassThru
if (-not $proc.WaitForExit($TimeoutSec * 1000)) {
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    throw "[$Label] -DEVBENCH timed out after $TimeoutSec s"
}

$srcReport = Join-Path $debugDir 'DEVBENCH_REPORT.TXT'
$dstReport = Join-Path $OutDir "${Label}_DEVBENCH_REPORT.TXT"
if (Test-Path $srcReport) {
    Copy-Item $srcReport $dstReport -Force
    Write-Host "[$Label] report saved to $dstReport"
    Get-Content $dstReport | Write-Host
} else {
    Write-Warning "[$Label] DEVBENCH_REPORT.TXT was not produced"
}
Write-Host "[$Label] completed exit=$($proc.ExitCode)"
exit $proc.ExitCode

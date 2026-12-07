<#
  Captures v2 Shell & Developer Benchmark UI screenshots (-SHELLSHOT=) inside an isolated scratch directory
  on the private desktop. Must only be invoked through run_isolated.ps1 -Kind script.
#>
param(
    [string]$Exe = '',
    [string]$Label = 'shellshot',
    [int]$TimeoutSec = 180,
    [string]$ScratchDir = 'C:\Westwood\_scratch_iso\SHELLSHOT',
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
if (-not $OutDir) {
    $resRoot = if ($env:SUN_ISO_RESULTS) { $env:SUN_ISO_RESULTS } else { Join-Path $BenchDir 'results' }
    $OutDir = Join-Path $resRoot "${Label}_shots"
}
New-Item -ItemType Directory -Force -Path $ScratchDir, $OutDir | Out-Null
$ScratchFull = (Resolve-Path $ScratchDir).Path.TrimEnd('\')
if ($ScratchFull -ieq $DataDir) { throw 'ScratchDir must not be the install folder' }

$RunExe = Join-Path $ScratchFull 'Game_shell.exe'
Copy-Item $Exe $RunExe -Force
$exeDir = Split-Path -Parent $Exe
foreach ($d in @($exeDir, $DataDir)) {
    Get-ChildItem $d -Filter '*.dll' -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike '* (*' } |
        ForEach-Object { Copy-Item $_.FullName (Join-Path $ScratchFull $_.Name) -Force }
}

$UserDir = Join-Path $ScratchFull 'user'
$SaveDir = Join-Path $UserDir 'Saved Games'
New-Item -ItemType Directory -Force -Path $UserDir, $SaveDir | Out-Null

# Copy a few real saves (and sidecar .PRV thumbnails if present) for Archive showcase.
$installSaves = Join-Path $DataDir 'Saved Games'
if (Test-Path $installSaves) {
    Get-ChildItem $installSaves -Filter '*.SAV' | Sort-Object LastWriteTime -Descending | Select-Object -First 5 | ForEach-Object {
        Copy-Item $_.FullName (Join-Path $SaveDir $_.Name) -Force
        $prv = [System.IO.Path]::ChangeExtension($_.FullName, '.PRV')
        if (Test-Path $prv) {
            Copy-Item $prv (Join-Path $SaveDir ([System.IO.Path]::GetFileName($prv))) -Force
        }
    }
}

$SunIni = Join-Path $UserDir 'SUN.INI'
$sun = Get-Content (Join-Path $DataDir 'SUN.INI')
$sun = $sun -replace '^(?i)Fullscreen=.*$', 'Fullscreen=no' `
            -replace '^(?i)Video\.Windowed=.*$', 'Video.Windowed=yes' `
            -replace '^(?i)ScreenWidth=.*$', 'ScreenWidth=1920' `
            -replace '^(?i)ScreenHeight=.*$', 'ScreenHeight=1080' `
            -replace '^(?i)WindowWidth=.*$', 'WindowWidth=1920' `
            -replace '^(?i)WindowHeight=.*$', 'WindowHeight=1080' `
            -replace '^(?i)PlayIntro=.*$', 'PlayIntro=no'
if ($sun -match '(?im)^Developer=') {
    $sun = $sun -replace '^(?i)Developer=.*$', 'Developer=yes'
} else {
    $hasDbg = $false
    $out = @()
    foreach ($line in $sun) {
        $out += $line
        if ($line -match '^\s*\[Debug\]\s*$') {
            $out += 'Developer=yes'
            $hasDbg = $true
        }
    }
    if (-not $hasDbg) { $out += @('', '[Debug]', 'Developer=yes') }
    $sun = $out
}
Set-Content -Path $SunIni -Value $sun -Encoding ASCII
Set-DiscordOffInIni -IniPath $SunIni

$StageOut = Join-Path $ScratchFull 'shots'
New-Item -ItemType Directory -Force -Path $StageOut | Out-Null

$args = @("-SHELLSHOT=$StageOut", '-MULTIINSTANCE', "`"-DATADIR=$DataDir`"", "`"-USERDIR=$UserDir`"")
Write-Host "[$Label] capturing shell visuals to $StageOut"
$proc = Start-Process -FilePath $RunExe -ArgumentList $args -WorkingDirectory $ScratchFull -PassThru
if (-not $proc.WaitForExit($TimeoutSec * 1000)) {
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    throw "[$Label] -SHELLSHOT timed out after $TimeoutSec s"
}

Add-Type -AssemblyName System.Drawing
foreach ($bmp in Get-ChildItem $StageOut -Filter '*.bmp') {
    $png = [System.IO.Path]::ChangeExtension($bmp.FullName, '.png')
    $img = [System.Drawing.Bitmap]::FromFile($bmp.FullName)
    $img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
    $img.Dispose()
}
foreach ($item in Get-ChildItem $StageOut -File) {
    Copy-Item $item.FullName (Join-Path $OutDir $item.Name) -Force
}
Write-Host "[$Label] completed exit=$($proc.ExitCode)"
exit $proc.ExitCode

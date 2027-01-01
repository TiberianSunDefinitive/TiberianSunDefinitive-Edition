# SPDX-License-Identifier: MIT
# Configures and builds Release x64 discord-bridge.exe and stages Discord/ files.
param(
    [string]$SdkDir = $env:DISCORD_SDK_DIR,
    [string]$BuildDir = '',
    [string]$StageDir = ''
)
$ErrorActionPreference = 'Stop'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$pathsScript = Join-Path $here '..\..\paths.ps1'
if (Test-Path -LiteralPath $pathsScript) {
    . $pathsScript
}

if (-not $SdkDir -and (Get-Variable -Name SunWork -ErrorAction SilentlyContinue)) {
    $SdkDir = Join-Path $SunWork 'thirdparty\discord_social_sdk'
}
if (-not $BuildDir) {
    $BuildDir = Join-Path $here 'build'
}
if (-not $StageDir) {
    $StageDir = Join-Path $BuildDir 'stage\Discord'
}

if (-not $SdkDir -or -not (Test-Path -LiteralPath (Join-Path $SdkDir 'include\discordpp.h'))) {
    throw "Discord Social SDK not found. Pass -SdkDir <path> or set DISCORD_SDK_DIR (expected include\discordpp.h)."
}

$cmake = 'C:\Program Files\CMake\bin\cmake.exe'
if (-not (Test-Path -LiteralPath $cmake)) {
    $cmake = 'cmake'
}

& $cmake -S $here -B $BuildDir -G 'Visual Studio 17 2022' -A x64 "-DDISCORD_SDK_DIR=$($SdkDir -replace '\\', '/')"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)" }

& $cmake --build $BuildDir --config Release --target discord-bridge
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

New-Item -ItemType Directory -Force $StageDir | Out-Null

$exeSrc = Join-Path $BuildDir 'Release\discord-bridge.exe'
$dllSrc = Join-Path $SdkDir 'bin\release\discord_partner_sdk.dll'
$noticesSrc = Join-Path $SdkDir 'License-Notices.txt'

Copy-Item -LiteralPath $exeSrc -Destination (Join-Path $StageDir 'discord-bridge.exe') -Force
Copy-Item -LiteralPath $dllSrc -Destination (Join-Path $StageDir 'discord_partner_sdk.dll') -Force
if (Test-Path -LiteralPath $noticesSrc) {
    Copy-Item -LiteralPath $noticesSrc -Destination (Join-Path $StageDir 'License-Notices.txt') -Force
}

Write-Host "Staged Discord bridge to $StageDir"

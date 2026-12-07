# SPDX-License-Identifier: MIT
# Configures and builds Release x64 discord-bridge.exe and stages Discord/ files.
$ErrorActionPreference = 'Stop'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here '..\..\paths.ps1')

$sdkDir = "$SunWork\thirdparty\discord_social_sdk"
$buildDir = "$SunWork\_scratch\build-discord-bridge"
$stageDir = "$SunWork\_scratch\discord-bridge-stage\Discord"

if (-not (Test-Path -LiteralPath "$sdkDir\include\discordpp.h")) {
    throw "Discord Social SDK not found at $sdkDir"
}

$cmake = 'C:\Program Files\CMake\bin\cmake.exe'
if (-not (Test-Path -LiteralPath $cmake)) {
    $cmake = 'cmake'
}

& $cmake -S $here -B $buildDir -G 'Visual Studio 17 2022' -A x64 "-DDISCORD_SDK_DIR=$($sdkDir -replace '\\', '/')"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)" }

& $cmake --build $buildDir --config Release --target discord-bridge
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

New-Item -ItemType Directory -Force $stageDir | Out-Null

$exeSrc = "$buildDir\Release\discord-bridge.exe"
$dllSrc = "$sdkDir\bin\release\discord_partner_sdk.dll"
$noticesSrc = "$sdkDir\License-Notices.txt"

Copy-Item -LiteralPath $exeSrc -Destination "$stageDir\discord-bridge.exe" -Force
Copy-Item -LiteralPath $dllSrc -Destination "$stageDir\discord_partner_sdk.dll" -Force
Copy-Item -LiteralPath $noticesSrc -Destination "$stageDir\License-Notices.txt" -Force

Write-Host "Staged Discord bridge to $stageDir"

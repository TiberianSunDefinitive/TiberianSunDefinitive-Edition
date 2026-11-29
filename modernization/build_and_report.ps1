# Builds OpenTS (Release; x64 once the checkout carries the x64 port, Win32 before) and writes everything Claude needs to read into modernization/build_report.log.
# Run from anywhere: right-click > Run with PowerShell. Needs VS 2022 + CMake (see OpenTS-src\docs\BUILDING.md).
$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot 'paths.ps1')
$root   = $SunGame
$src    = $SunEngine
$report = Join-Path $SunMod 'build_report.log'   # a *.log file is ignored by git; the game folder no longer collects the report
"=== build started $(Get-Date -Format s) ===" | Out-File $report -Encoding utf8
Push-Location $src
$x64 = [bool](Select-String -Path (Join-Path $src 'code\CMakeLists.txt') -Pattern 'x64 is the supported build' -SimpleMatch -Quiet)
$arch = if ($x64) { 'x64' } else { 'Win32' }
$bd = if ($x64) { 'build-x64' } else { 'build' }
& cmake -S . -B $bd -G "Visual Studio 17 2022" -A $arch 2>&1 | Out-File $report -Append -Encoding utf8
& cmake --build $bd --config Release 2>&1 | Out-File $report -Append -Encoding utf8
"=== exit code: $LASTEXITCODE ===" | Out-File $report -Append -Encoding utf8
Pop-Location
# Latest BENCH lines and FPS from the newest debug log
$log = Get-ChildItem (Join-Path $root 'Debug') -Filter 'DEBUG_*.LOG' | Sort-Object LastWriteTime | Select-Object -Last 1
if ($log) {
  "=== latest log: $($log.Name) ===" | Out-File $report -Append -Encoding utf8
  Select-String -Path $log.FullName -Pattern 'BENCH|Average FPS|renderer is' | Select-Object -Last 12 |
    ForEach-Object { $_.Line } | Out-File $report -Append -Encoding utf8
}
"=== done ===" | Out-File $report -Append -Encoding utf8
Write-Host "Wrote $report"; Pause

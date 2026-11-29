# <DEV>, <GAME>, <WORK>, <DIST> are the four folders of paths.json (paths.ps1); today <GAME> and <DEV> are both C:\Westwood\SUN.
# Serialises OpenTS builds between concurrent agents with a system-wide mutex.
# Usage: powershell -ExecutionPolicy Bypass -File <DEV>\modernization\build_locked.ps1
. (Join-Path $PSScriptRoot 'paths.ps1')
$m = New-Object System.Threading.Mutex($false, 'Global\OpenTSBuildLock')
try {
    if (-not $m.WaitOne([TimeSpan]::FromMinutes(30))) { Write-Output 'BUILD LOCK TIMEOUT'; exit 2 }
    # A checkout with the x64 port builds in build-x64 (build_all_locked.ps1 configures it); an older one in build.
    $repo = $SunEngine
    $x64 = [bool](Select-String -Path "$repo\code\CMakeLists.txt" -Pattern 'x64 is the supported build' -SimpleMatch -Quiet)
    $bd = if ($x64) { "$repo\build-x64" } else { "$repo\build" }
    $out = & cmake --build $bd --config Release --target OpenTS 2>&1
    $errs = @($out | Select-String ' error ')
    $errs | Select-Object -First 40 | ForEach-Object { $_.Line.Trim() }
    Write-Output ('ERRORS:' + $errs.Count)
    $out | Select-Object -Last 2
}
finally { $m.ReleaseMutex() | Out-Null; $m.Dispose() }

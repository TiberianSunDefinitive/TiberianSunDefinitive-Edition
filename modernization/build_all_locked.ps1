# <DEV>, <GAME>, <WORK>, <DIST> are the four folders of paths.json (paths.ps1); today <GAME> and <DEV> are both C:\Westwood\SUN.
# Serialises shader and engine builds between concurrent agents with the same
# system-wide mutex as build_locked.ps1. Never call build_locked.ps1 or
# build_shaders.ps1 directly while other agents are working; use this.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File <DEV>\modernization\build_all_locked.ps1            # engine only
#   powershell -ExecutionPolicy Bypass -File <DEV>\modernization\build_all_locked.ps1 -Shaders   # shaders, then engine
#   powershell -ExecutionPolicy Bypass -File <DEV>\modernization\build_all_locked.ps1 -Tests     # engine, then ctest
#   ... -Deploy <GAME> -BackupTag pre-batch4   # after a clean engine build, copy Game.exe, Game.pdb and
#                                                        # Game.map there while the lock is still held, so the three
#                                                        # come from one link; the files replaced are kept as
#                                                        # <name>.<tag>.bak. Orchestrator only: agents never deploy.
#                                                        # An x64 build deploys its Language.dll as well.
#
# The build is 64-bit (OpenTS-src\build-x64) once the checkout carries the x64 port, and 32-bit
# (OpenTS-src\build) before that.
param([switch]$Shaders, [switch]$Tests, [string]$Deploy = '', [string]$BackupTag = '')
. (Join-Path $PSScriptRoot 'paths.ps1')

$m = New-Object System.Threading.Mutex($false, 'Global\OpenTSBuildLock')
$held = $false
try {
    try { $held = $m.WaitOne([TimeSpan]::FromMinutes(45)) } catch [System.Threading.AbandonedMutexException] { $held = $true }
    if (-not $held) { Write-Output 'BUILD LOCK TIMEOUT'; exit 2 }

    if ($Shaders) {
        $sout = & powershell -ExecutionPolicy Bypass -File "$PSScriptRoot\tools\build_shaders.ps1" 2>&1
        $sok = ($LASTEXITCODE -eq 0) -and ($sout | Select-String 'shader outputs successfully')
        if (-not $sok) {
            Write-Output 'SHADERS: FAILED'
            $sout | Where-Object { $_ -notmatch '^OK: ' } | Select-Object -Last 40
            exit 3
        }
        Write-Output ('SHADERS: ' + (($sout | Select-String 'shader outputs successfully').Line))
    }

    # The checkout names the architecture it supports. A checkout with the x64 port builds 64-bit
    # into build-x64, configured on first use; an older one keeps the 32-bit build folder.
    $repo = $SunEngine
    $x64 = [bool](Select-String -Path "$repo\code\CMakeLists.txt" -Pattern 'x64 is the supported build' -SimpleMatch -Quiet)
    $bd = if ($x64) { "$repo\build-x64" } else { "$repo\build" }
    if ($x64 -and -not (Test-Path "$bd\CMakeCache.txt")) {
        $cfg = & cmake -S $repo -B $bd -G 'Visual Studio 17 2022' -A x64 "-DTS_RUN_DIR=$repo\RunOut" 2>&1
        if ($LASTEXITCODE -ne 0) {
            Write-Output 'CONFIGURE x64: FAILED'
            $cfg | Select-Object -Last 30
            exit 1
        }
        Write-Output 'CONFIGURE x64: OK'
    }
    Write-Output ('ARCH: ' + $(if ($x64) { 'x64' } else { 'Win32' }))

    # A 64-bit Game.exe loads only a 64-bit Language.dll, so the x64 build makes both.
    $targets = if ($x64) { @('OpenTS', 'Language') } else { @('OpenTS') }
    $out = & cmake --build $bd --config Release --target @targets 2>&1
    $errs = @($out | Select-String ' error ')
    $errs | Select-Object -First 40 | ForEach-Object { $_.Line.Trim() }
    Write-Output ('ERRORS:' + $errs.Count)
    $out | Select-Object -Last 2
    if ($errs.Count -gt 0) { exit 1 }

    if ($Deploy -ne '') {
        $src = "$repo\RunOut"
        $names = if ($x64) { @('Game.exe', 'Game.pdb', 'Game.map', 'Language.dll') } else { @('Game.exe', 'Game.pdb', 'Game.map') }
        try {
            if ($BackupTag -ne '') {
                # Backups go to <DIST>\_archive\builds, never into the game folder. The linker map lives in <DIST>\symbols
                # (the game does not read it; Game.pdb stays beside Game.exe because the crash handler reads it there).
                foreach ($f in $names) {
                    $to = if ($f -eq 'Game.map') { Join-Path $SunDist 'symbols\Game.map' } else { Join-Path $Deploy $f }
                    $bakDir = Join-Path $SunDist '_archive\builds'; New-Item -ItemType Directory -Force -Path $bakDir | Out-Null
                    $bak = Join-Path $bakDir ((Split-Path $to -Leaf) + ".$BackupTag.bak")
                    if ((Test-Path $to) -and -not (Test-Path $bak)) { Copy-Item $to $bak -ErrorAction Stop }
                }
            }
            foreach ($f in $names) {
                $dest = if ($f -eq 'Game.map') { Join-Path $SunDist 'symbols' } else { $Deploy }
                New-Item -ItemType Directory -Force -Path $dest | Out-Null
                Copy-Item (Join-Path $src $f) (Join-Path $dest $f) -Force -ErrorAction Stop
            }
            $exe = Get-Item (Join-Path $Deploy 'Game.exe')
            Write-Output ('DEPLOY: OK ' + $exe.Length + ' bytes ' + (Get-FileHash $exe.FullName -Algorithm SHA1).Hash.Substring(0, 12))
        }
        catch {
            Write-Output ('DEPLOY: FAILED ' + $_.Exception.Message)
            exit 4
        }
    }

    if ($Tests) {
        $tb = & cmake --build $bd --config Release 2>&1
        $terrs = @($tb | Select-String ' error ')
        Write-Output ('TEST BUILD ERRORS:' + $terrs.Count)
        $terrs | Select-Object -First 20 | ForEach-Object { $_.Line.Trim() }
        Push-Location $bd
        $t = & ctest -C Release --output-on-failure 2>&1
        Pop-Location
        $t | Select-Object -Last 25
    }
}
finally { if ($held) { $m.ReleaseMutex() | Out-Null }; $m.Dispose() }

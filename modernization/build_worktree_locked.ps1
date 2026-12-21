# <DEV>, <GAME>, <WORK>, <DIST> are the four folders of paths.json (paths.ps1); today <GAME> and <DEV> are both C:\Westwood\SUN.
# Builds an OpenTS engine worktree (C:\Westwood\SUN\_worktrees\<name>) under the same system-wide
# mutex as build_all_locked.ps1, so agents in different worktrees never build at the same time.
# It never touches the main checkout's build folders and never deploys.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File <DEV>/modernization/build_worktree_locked.ps1 -Worktree <DEV>/_worktrees/<name>          # engine + Language.dll
#   ... -Tests                                                                                                                                         # then every test target and ctest
#
# What it does for the worktree:
#   - thirdparty\bgfx.cmake is an empty folder in a worktree; it is junctioned to the main checkout's copy for
#     the build and the junction is removed (non-recursively) afterwards.
#   - code\shaders\generated is copied from the main checkout when the worktree has none. A worktree that edits
#     shaders must regenerate its own copy before building (see the lighting brief).
#   - Output goes to <worktree>\build-x64 and <worktree>\RunOut.
# Waiting for the lock is normal while other agents build. On 'BUILD LOCK TIMEOUT', run it again.
param([Parameter(Mandatory = $true)][string]$Worktree, [switch]$Tests)
. (Join-Path $PSScriptRoot 'paths.ps1')

$wt = (Resolve-Path $Worktree).Path.TrimEnd('\')
$main = $SunEngine
if ($wt -ieq $main) { Write-Output 'Use build_all_locked.ps1 for the main checkout.'; exit 5 }
if (-not (Test-Path "$wt\code\CMakeLists.txt")) { Write-Output "Not an engine checkout: $wt"; exit 5 }

$m = New-Object System.Threading.Mutex($false, 'Global\OpenTSBuildLock')
$held = $false
$madeJunction = $false
$madeJunctions = [System.Collections.Generic.List[string]]::new()
$link = "$wt\thirdparty\bgfx.cmake"
try {
    try { $held = $m.WaitOne([TimeSpan]::FromMinutes(120)) } catch [System.Threading.AbandonedMutexException] { $held = $true }
    if (-not $held) { Write-Output 'BUILD LOCK TIMEOUT'; exit 2 }

    # bgfx: junction the main checkout's copy in for the duration of the build.
    $needJunction = $true
    if (Test-Path $link) {
        $item = Get-Item $link -Force
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { $needJunction = $false }
        elseif (@(Get-ChildItem $link -Force).Count -gt 0) { $needJunction = $false }
        else { Remove-Item $link -Force }
    }
    if ($needJunction) {
        & cmd /c mklink /J "$link" "$main\thirdparty\bgfx.cmake" | Out-Null
        if (-not (Test-Path "$link\CMakeLists.txt")) { Write-Output 'BGFX JUNCTION: FAILED'; exit 6 }
        $madeJunction = $true
    }

    # Additional submodules (SDL, miniaudio, doctest) when declared in .gitmodules and empty/missing.
    $gitmodulesText = if (Test-Path "$wt\.gitmodules") { Get-Content "$wt\.gitmodules" -Raw } else { '' }
    foreach ($sub in @('SDL', 'miniaudio', 'doctest')) {
        if ($gitmodulesText -notmatch [regex]::Escape("thirdparty/$sub")) { continue }
        $subLink = "$wt\thirdparty\$sub"
        $needSubJunction = $true
        if (Test-Path $subLink) {
            $item = Get-Item $subLink -Force
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { $needSubJunction = $false }
            elseif (@(Get-ChildItem $subLink -Force).Count -gt 0) { $needSubJunction = $false }
            else { Remove-Item $subLink -Force }
        }
        if ($needSubJunction) {
            $mainSub = "$main\thirdparty\$sub"
            $upstreamSub = "$SunWorktrees\upstream326\thirdparty\$sub"
            $mainHasExpected = (Test-Path $mainSub) -and @(Get-ChildItem $mainSub -Force).Count -gt 0
            if ($sub -eq 'miniaudio' -and $mainHasExpected -and -not (Test-Path "$mainSub\extras\stb_vorbis.c")) {
                $mainHasExpected = $false
            }
            $subTarget = if ($mainHasExpected) {
                $mainSub
            } elseif ((Test-Path $upstreamSub) -and @(Get-ChildItem $upstreamSub -Force).Count -gt 0) {
                $upstreamSub
            } else {
                $null
            }
            if ($subTarget) {
                & cmd /c mklink /J "$subLink" "$subTarget" | Out-Null
                if ($LASTEXITCODE -ne 0 -or -not (Test-Path $subLink)) { Write-Output "SUBMODULE JUNCTION ($sub): FAILED"; exit 6 }
                $madeJunctions.Add($subLink)
            }
        }
    }

    # Shader headers: borrow the main checkout's when the worktree has none.
    if (-not (Test-Path "$wt\code\shaders\generated") -and (Test-Path "$main\code\shaders\generated")) {
        Copy-Item "$main\code\shaders\generated" "$wt\code\shaders\generated" -Recurse
        Write-Output 'SHADERS: copied generated headers from the main checkout'
    }

    $bd = "$wt\build-x64"
    if (-not (Test-Path "$bd\CMakeCache.txt")) {
        $cfg = & cmake -S $wt -B $bd -G 'Visual Studio 17 2022' -A x64 "-DTS_RUN_DIR=$wt\RunOut" "-DOPENTS_MODERNIZATION_DIR=$($SunMod -replace '[\\]','/')" 2>&1
        if ($LASTEXITCODE -ne 0) {
            Write-Output 'CONFIGURE x64: FAILED'
            $cfg | Select-Object -Last 30
            exit 1
        }
        Write-Output 'CONFIGURE x64: OK'
    }

    $out = & cmake --build $bd --config Release --target OpenTS Language 2>&1
    $errs = @($out | Select-String ' error ')
    $errs | Select-Object -First 40 | ForEach-Object { $_.Line.Trim() }
    Write-Output ('ERRORS:' + $errs.Count)
    $out | Select-Object -Last 2
    if ($errs.Count -gt 0) { exit 1 }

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
finally {
    if ($madeJunction) {
        & cmd /c rmdir "$link" | Out-Null
        if (-not (Test-Path $link)) { New-Item -ItemType Directory -Path $link | Out-Null }
    }
    foreach ($j in $madeJunctions) {
        & cmd /c rmdir "$j" | Out-Null
        if (-not (Test-Path $j)) { New-Item -ItemType Directory -Path $j | Out-Null }
    }
    if ($held) { $m.ReleaseMutex() | Out-Null }
    $m.Dispose()
}

# The single setting for the four project folders (see paths.json, same folder as this file).
#
#   . "$PSScriptRoot\paths.ps1"          (a script in this folder)
#   . "$PSScriptRoot\..\paths.ps1"       (a script one folder down, and so on)
#
# Sets $SunGame (installed game, the folder that is packaged), $SunDev (holds OpenTS-src, modernization, _worktrees),
# $SunWork (Reference and asset-generation material), $SunDist (packages, backups, archives), and the shortcuts
# $SunMod ($SunDev\modernization), $SunEngine ($SunDev\OpenTS-src), $SunWorktrees ($SunDev\_worktrees).
# Order: environment variable SUN_GAME_DIR / SUN_DEV_DIR / SUN_WORK_DIR / SUN_DIST_DIR, then paths.json, then the literals below.
# Paths come back with backslashes and no trailing separator.
$_sunDefaults = @{ game = 'C:/Westwood/SUN'; dev = 'C:/Westwood/SUN-dev'; work = 'C:/Westwood/SUN-dev/work'; dist = 'C:/Westwood/SUN-dev/dist'; media = '' }
$_sunJson = Join-Path $PSScriptRoot 'paths.json'
if (Test-Path -LiteralPath $_sunJson) {
    try {
        $_j = Get-Content -LiteralPath $_sunJson -Raw -Encoding UTF8 | ConvertFrom-Json
        foreach ($_k in @('game', 'dev', 'work', 'dist', 'media')) { if ($_j.$_k) { $_sunDefaults[$_k] = [string]$_j.$_k } }
    } catch { }
}
function _SunNorm([string]$p) { return ($p -replace '/', '\').TrimEnd('\') }
$SunGame = _SunNorm $(if ($env:SUN_GAME_DIR) { $env:SUN_GAME_DIR } else { $_sunDefaults.game })
$SunDev  = _SunNorm $(if ($env:SUN_DEV_DIR)  { $env:SUN_DEV_DIR }  else { $_sunDefaults.dev })
$SunWork = _SunNorm $(if ($env:SUN_WORK_DIR) { $env:SUN_WORK_DIR } else { $_sunDefaults.work })
$SunDist = _SunNorm $(if ($env:SUN_DIST_DIR) { $env:SUN_DIST_DIR } else { $_sunDefaults.dist })
$SunMedia = _SunNorm $(if ($env:SUN_MEDIA_DIR) { $env:SUN_MEDIA_DIR } elseif ($_sunDefaults.media) { $_sunDefaults.media } else { $SunWork })   # source media, cutscene data, thirdparty, legacy install (default: work)
$SunMod       = "$SunDev\modernization"
$SunEngine    = "$SunDev\OpenTS-src"
$SunWorktrees = "$SunDev\_worktrees"
Remove-Variable _sunDefaults, _sunJson, _j, _k -ErrorAction SilentlyContinue -WhatIf:$false

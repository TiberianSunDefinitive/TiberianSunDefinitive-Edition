<#
.SYNOPSIS
  Rebuilds the project's game-data archives (SUNFIRST, PCACHE, EXPAND99, EXPAND98, EXPAND97) from SUN-dev/game-src.

.DESCRIPTION
  game-src (<DEV>/game-src) is the editable source of the project's art, INI files and sounds that the game reads from
  archives: one folder per archive (SUNFIRST, PCACHE, EXPAND99, EXPAND98, EXPAND97), files below it under the paths the engine
  uses. This script packs every folder (or the ones named) into <Out>/<NAME>.MIX plus <NAME>.MIX.names.json, reads each
  archive back, compares every member with its source and checks the names against the stock archives. It writes
  nothing into the game folder unless -Out names it. To deploy: run it with -Out <game folder> (the loose files of the
  same name in the game folder still win over an archive member, so remove or move a loose copy when it should not).
  Never run it while the game is running from the game folder.

.PARAMETER Out        target folder (default <DIST>/_build/game-data)
.PARAMETER Archive    only these archives, e.g. -Archive EXPAND99,PCACHE
.PARAMETER Folders    only members below these top-level folders (the public package takes -Archive EXPAND98 -Folders Speech,Taunts)
.PARAMETER Src        another game-src folder
.PARAMETER NoStockCheck  skip the id check against the stock archives (reads about 6 GB less)

.EXAMPLE
  powershell -NoProfile -File pack_game_data.ps1 -Out C:/Westwood/SUN-dist/_build/game-data
#>
param(
  [string]$Out = '',
  [string[]]$Archive = @(),
  [string[]]$Folders = @(),
  [string]$Src = '',
  [switch]$NoStockCheck
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\..\paths.ps1')
$py = Join-Path $PSScriptRoot 'pack_game_data.py'
$a = @('-I', $py)
if ($Src) { $a += @('--src', $Src) }
if ($Out) { $a += @('--out', $Out) }
foreach ($n in $Archive) { $a += @('--archive', $n) }
if ($Folders.Count -gt 0) { $a += @('--folders', ($Folders -join ',')) }
if ($NoStockCheck) { $a += '--no-stock-check' }
& py @a
exit $LASTEXITCODE

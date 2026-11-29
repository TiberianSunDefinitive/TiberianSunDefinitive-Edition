# Packages

> Folder roles (one setting, `modernization/paths.json`, read by `paths.ps1` and `tools/sunpaths.py`): `<GAME>` is the installed game (`C:\Westwood\SUN`); `<DEV>` holds `OpenTS-src`, `modernization` and `_worktrees` (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-dev`); `<WORK>` holds `Reference` and generation material (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-work`); `<DIST>` holds packages, backups and archives (`C:\Westwood\SUN-dist`). Read each placeholder as the folder that file names.


This folder holds the recipe for a distributable Tiberian Sun Definitive Edition game: a list of files (`manifest.json`) and a script
that copies them (`build_package.ps1`). A package is always built by the script, never put together by hand.

## The two packages

| Package | For | Contains |
|---|---|---|
| `full` | private use only | everything the game needs, including the original Westwood/EA archives (`*.MIX`, `MOVIES*.MIX`), the stock soundtrack (`Music`), the upscaled cutscene clips and the original loose maps |
| `public` | anything public | the project's own files and third-party items with their licence notices. **No** original archives, movies or music |

**A public package needs the player's own Tiberian Sun and Firestorm game data copied beside it, and is not playable alone.**
The full package must never be published.

## What the manifest says

`manifest.json` lists every file and folder a game needs. Each entry has:
- `class`: `required` (the game does not start, or a listed mode breaks, without it) or `optional feature` (the game runs, one feature degrades);
- `licence`: `project files`, `original game data`, or `third-party with notice`;
- `packages`: `full`, or `full` and `public`.

It does not list anything created while the game runs (Profiles, Saved Games, Cache, rmcache, Debug, Exceptions, SUN.INI and so on),
any backup (`*.bak`, `*.pre-*`, `*_backup_*`), symbols and maps (`Game.pdb`, `Game.map`), or any development file
(`modernization`, `OpenTS-src`, `_worktrees`, Reference, Extras, Documentation, and similar). The script also holds a never-package
list and stops if one of those files would be included.

Entries marked `review_licence` (Chatter, BuildingSounds, Ambient) hold sounds derived from other games' voices; the owner has not
yet ruled on their licence, so they are in both packages for now.

## Building

From PowerShell (Windows PowerShell 5.1 or newer):

```
powershell -NoProfile -File <DEV>/modernization/package/build_package.ps1 -Kind public -WhatIf
powershell -NoProfile -File <DEV>/modernization/package/build_package.ps1 -Kind full
```

- The version is read from `OpenTS-src/CMakeLists.txt` (`project(OpenTS VERSION x.y.z ...)`). Output goes to
  `C:/Westwood/SUN-dist/<version>-<full|public>/`. Files are copied, never moved. The game folder is not changed.
- `-WhatIf` lists every file with its size and prints the totals. It copies nothing, creates nothing and calculates no checksums.
- A real build writes `SHA256SUMS.txt` (one line per file), `FILECOUNT.txt` and `PACKAGE-INFO.txt` into the package folder.
- The script stops with an error if a manifest entry matches no file, if a never-package file would be included, or if the target
  folder already holds files. Nothing is overwritten.
- Options: `-GameDir`, `-DistRoot`, `-Manifest` (for tests with another manifest).
- A full package is about 7.4 GB (5,348 files) and a public one about 0.34 GB (4,766 files) on 2026-11-27. The full package needs
  that much free space on the drive of `SUN-dist`; the script checks it.

## Checking a package

After a real build, start the game from the package folder (like the `SUN_x64_proto` test copy) and run a skirmish. Verify the files
with `SHA256SUMS.txt`:

```
cd C:/Westwood/SUN-dist/<version>-full
Get-Content SHA256SUMS.txt | ForEach-Object {
  $h, $f = $_ -split ' \*', 2
  if ((Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLower() -ne $h) { "MISMATCH $f" }
}
```

## Check before every commit: no file over 50 MB

Git cannot ignore by size, so run this on the staged files before each commit. It prints any staged file over 50 MB; the list must be empty:

```
git diff --cached --name-only -z | ForEach-Object { $_ -split "`0" } | Where-Object { $_ -and (Test-Path -LiteralPath $_) -and ((Get-Item -LiteralPath $_).Length -gt 50MB) }
```

## Keeping the manifest right

When a file is added to the game that the engine reads, add it to `manifest.json` in the same change. If a build stops on a missing
entry, either the file was moved or deleted (fix the game folder) or the manifest is stale (fix the entry). The old file list of what the
game reads is in `modernization/docs/_triage/cleanup-inventory-runtime.md`.

## Project archives (after the cleanup of 2026-11-28)

The project's art, INI files and sounds that the engine can read from an archive are in `SUNFIRST.MIX`, `PCACHE.MIX`, `EXPAND99.MIX`, `EXPAND98.MIX` and `EXPAND97.MIX`
in the game folder (sources: `<DEV>/game-src`, built by `modernization/tools/mix/pack_game_data.ps1`). The manifest lists the five archives
(`project_archives`) instead of the loose files inside them. Both packages take `SUNFIRST.MIX`, `PCACHE.MIX` and `EXPAND99.MIX`. `EXPAND97.MIX` (chatter) is full only.
`EXPAND98.MIX` holds Speech, Taunts, BuildingSounds and Ambient; the full package takes the archive as it is, the public package gets a build of only
`Speech` and `Taunts` (`public_variant` in the manifest: a real build runs `pack_game_data.ps1 -Archive EXPAND98 -Folders Speech,Taunts` into
`<DIST>/_build`, `-WhatIf` only sizes it). If you add a file to a packed kind, add it in `game-src` and rebuild the archives; the package script
does not look inside archives.

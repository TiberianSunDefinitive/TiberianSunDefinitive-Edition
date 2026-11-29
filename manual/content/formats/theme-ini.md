---
format_id: theme-ini
title: THEME.INI
summary: Registers music theme IDs and their playlist metadata.
kind: file
filenames:
  - THEME.INI
  - THEME01.INI
key_scopes:
  - file: theme01.ini
    section:
      kind: identifier
      source: theme
related:
  - { type: format, id: aud }
source_files:
  - code/init.cpp
  - code/theme.cpp
---

Startup reads `THEME.INI` and `THEME01.INI` into one database and builds the theme list from it. Whichever files are present are read, the expansion's file over the base one. Either file alone is enough, and initialization stops only when neither can be read. Whether Firestorm is installed does not decide which file is read.

`[Themes]` values register theme IDs. Each ID names a section and an `.AUD` music file with the same base name. A later definition updates an existing ID instead of creating a duplicate.

```ini title="THEME.INI"
[Themes]
0=MYTHEME

[MYTHEME]
Name=Example theme
Length=180
Normal=yes
```

## Original score numbers

The scores of the original game keep fixed numbers in the theme list: Tiberian Sun's `INTRO` (0) to `IONSTORM` (21), then Firestorm's `FSMAP` (22) to `DMACHINE` (31). A map's Play Music action names a score by this number. Names the files list that are not original scores follow, in file order. A name is matched whole and without regard to letter case; it is never matched against part of another score's title. Where the files give no section for an original score, the game's own length, name and `Normal=`/`Repeat=` values apply.

## Mission and screen music

In a single-player mission, `[Basic] Theme=` in the map names the score the mission opens with, and a Play Music trigger or team script plays its score when it fires. The score is not started again if it is already playing, and the playlist continues after it. Nothing is forced when music is off, the score has no file, or the player removed it from the playlist. A saved game does not record the score playing, so a loaded mission continues with the playlist.

`Normal=no` scores stay out of the playlist but can still be named by a map or screen. The mission selection plays `MAPS`, or `FSMAP` for a Firestorm campaign. The World Domination Tour plays `FSMAP` while the side is chosen and `MAPS` on the territory map, and each repeats until the screen closes.

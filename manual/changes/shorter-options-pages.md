---
title: Shorter options pages, with paired settings on one row
category: feature
release: 26.12.17
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: audio-options
  effect: changed
---

Settings that took two rows now take one, and saved settings carry over:

- **Auto-save** is Off, 2, 5, 10 or 15 minutes.
- **Health bars** shows them on the selection only, on damaged vehicles, on damaged units and structures, or on everything visible.
- **Duck for announcer** is one slider whose lowest step is Off.
- Shuffle and repeat are set with the buttons of the music player only.

Some rows moved: Show hidden objects is under Interface, Units; Box select skips harvesters under Controls, Mouse; Income tick under Audio, Effects mix; the frame rate cap and the HDR settings are on the first Video page. The Video options are two pages instead of three.

Map border fade, shroud haze, headlight beams, isometric depth sort, pinging unofficial relays and the relay protocol no longer have an options row. Their keys in `SUN.INI` work as before. The Tiberian Sun box is gone from the list of games whose rooms are shown.

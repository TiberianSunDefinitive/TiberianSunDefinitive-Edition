---
title: Repair built-in screenshots, add menu and cutscene capture, clipboard copy, and Open Folder
category: fix
release: 26.12.20
targets:
- type: command
  id: ScreenCapture
  effect: changed
- type: system
  id: rendering
  effect: changed
- type: system
  id: v2-shell
  effect: changed
---

Built-in screenshots now save full-resolution, letterbox-trimmed PNG files with date-and-time names (`YYYY-MM-DD_HH-MM-SS.png`, with `_01` suffixes on same-second collisions) in the shared `Screenshots` folder, leaving any existing `SCRNxxxx.png` files untouched. Screenshots now work in menus, shell screens, and cutscenes as well as during a match, and rapid or same-frame captures no longer fail or bake the previous `"Screenshot saved"` notice into the next picture.

When `KEYBOARD.INI` sets no key for `Screen Capture` and `F11` is free, `F11` is assigned as its backup key; on the World Domination Tour holotable globe, plain `F1` through `F12` continue to select theatres without interference. Dropped graphics callbacks, HDR10 read-back allocation failures, and graphics device resets no longer stall the screenshot queue or erase the failure notice, and the writer thread releases its WIC factory and COM initialization on exit.

Under Options, Controls, a new `CAPTURE` group below `KEYBOARD` provides **Copy screenshot to clipboard** (`[Capture] CopyToClipboard` in `SUN.INI`, on by default; a busy or unavailable clipboard never loses the saved PNG or stalls the game) and an **OPEN FOLDER** button for the `Screenshots` folder.

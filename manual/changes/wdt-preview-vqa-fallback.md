---
title: Fall back to original VQA movies for the main menu tour preview
category: fix
release: 0.2.36
targets:
- type: system
  id: world-domination
  effect: changed
---

The main menu's World Domination Tour preview now falls back to `GDI_FLAG.VQA` and
`GENWIN01.VQA` when the upscaled MP4 files are not installed, matching the Skirmish and Options
menu previews. Installs without a `cutscenes` folder play the classic movies instead of showing
only the static globe.

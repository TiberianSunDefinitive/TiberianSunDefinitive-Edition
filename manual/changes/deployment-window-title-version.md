---
title: Add optional deployment window title and version to OPENTS.INI
category: feature
release: 26.12.18
targets:
- type: format
  id: opents-ini
  effect: changed
---

`OPENTS.INI` accepts `[Deployment]` `ProjectName` and `ProjectVersion`. Fields have control characters replaced with spaces, outer whitespace trimmed, and lengths capped at `96` and `48` bytes. `Create_Main_Window` applies the formatted title to both windowed and fullscreen windows while keeping the window class name `Tiberian Sun`, and diagnostic logs record non-empty branding without altering build ID, saves, or network compatibility.

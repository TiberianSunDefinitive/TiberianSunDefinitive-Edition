---
title: Added SidebarSide scenario key
category: feature
release: 26.12.18
targets:
- type: key
  id: SidebarSide
  effect: added
---

Adds `[Basic] SidebarSide=` for campaign scenarios so interface side archives and UI colors can differ from player country and `SpeechSide`. Persists across saves and falls back cleanly to the country side when omitted or invalid.

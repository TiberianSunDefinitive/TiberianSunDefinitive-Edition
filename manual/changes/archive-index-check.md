---
title: Leave out an archive whose index does not fit its file
category: fix
release: 26.12.20
targets:
- type: format
  id: mix
  effect: changed
---

An archive whose index names data outside its file is not used, and the debug log names the archive. With `CACHE.MIX`, `CONQUER.MIX`, `SOUNDS01.MIX`, `SOUNDS.MIX`, `SCORES.MIX` or a movie archive the game stops during startup instead.

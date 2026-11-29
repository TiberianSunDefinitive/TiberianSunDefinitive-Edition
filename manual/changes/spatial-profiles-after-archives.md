---
title: Sound profiles are read again once the archives are mounted
category: fix
release: 26.11.27
targets:
- type: system
  id: audio-options
  effect: changed
---

The sound engine starts before the game mounts its archives, so a `SPATIAL.INI` kept inside a project archive was not found and the game ran with no sound profiles: no ambient layer, no engine and footstep loops, and the stock effects in place of the replaced ones. The profiles are now read a second time after the archives are mounted. A loose `SPATIAL.INI` beside the game is read as before.

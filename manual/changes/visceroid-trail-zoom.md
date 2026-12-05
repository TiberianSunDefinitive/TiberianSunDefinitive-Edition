---
title: Visceroid slime trails no longer vanish when zoomed
category: fix
release: 26.12.0
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A moving visceroid's slime trail stopped when the camera was zoomed in, or whenever a frame took longer than a game tick: the zoomed view skips drawing a few ticks to keep the game speed, and the trail was only laid between two ticks drawn one after the other. The trail is now laid along the whole path since the last drawn frame, each mark at its own place and time, so it is the same at every zoom. Snow footprints and track marks and the hover and aircraft effects that read a unit's speed had the same fault and are fixed the same way. Up to 2048 slime marks are kept and every one on screen is drawn (640 and 480 before).

---
title: A destroyed structure breaks by its roof and walls
category: feature
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: key
  id: CollapseStyle
  effect: added
---

In the GPU world view, a destroyed structure no longer comes apart in upright slabs that sink as a flat picture. Its
picture is split into the roof, the two walls facing the camera and the parts standing above the roof, each cut along
its own lines, and each piece moves and turns in depth. With the new "Collapse style" row on the Video page (beside
"Building collapse"), "Crush" (the default) folds the walls floor by floor and brings the roof down onto them, "Fall"
drops the walls outward and the roof inside, and "Classic" keeps the earlier slabs. The smoke, fire, debris and lights
are unchanged. `[Video] CollapseStyle=` in `SUN.INI` (`Crush`, `Fall` or `Classic`; default `Crush`) holds the choice.
Only what is drawn changes; the game, saves, replays and multiplayer checksums are unaffected.

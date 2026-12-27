---
title: Structure animations keep their full detail when the structure changes state
category: fix
release: 26.12.20
targets:
- type: system
  id: rendering
  effect: changed
- type: key
  id: ZoomDetail
  effect: changed
---

With the camera zoomed in, the animations of a structure fell back to the enlarged look for one picture whenever the structure's look or task changed, for example when an Obelisk of Light spotted an enemy, and for three pictures when it fired. The structure was drawn twice in such a picture, and its animations were laid on the wrong copy. It is now drawn once.

---
title: Ground effects cover every set of open ground
category: fix
release: 26.11.26
targets:
- type: key
  id: GroundVariation
  effect: changed
---

In the GPU world view's true-colour look, the ground effects (tint, relief, macro variation, detail and scatter) skipped any set of open ground that the theatre INI does not name, so those tiles stood out beside their neighbours. Such a set now takes the ground class of its land type, plain or rough ground, or clear ground in the snow theatre, and gets the same effects. The tile choice that breaks up repetition still applies only to the named plain sets.

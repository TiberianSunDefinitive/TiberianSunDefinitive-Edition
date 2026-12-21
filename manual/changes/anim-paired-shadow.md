---
title: Add paired animation Shadow frames
category: feature
release: 26.12.18
targets:
- type: key
  id: Shadow
  effect: added
  scope: animtype
---

Animation types accept optional `Shadow=` (default `no`). When enabled on an SHP with at least two frames, usable stage counts and `Biggest` stay inside the first half while the second half draws darkened paired shadows on normal and flat paths (skipping tiled, bouncing, and flaming-guy animations).

---
title: Add animation Layer override
category: feature
release: 26.12.18
targets:
- type: key
  id: Layer
  effect: added
---

Animation types accept optional `Layer=` (`underground`, `surface`, `ground`, `air`, or `top`) for unattached animations. Attached animations stay in the ground layer, and flight level applies only to `air` and `top`. The underground EMP loop checks `Is_Foot()` so non-foot objects in `LAYER_UNDERGROUND` are skipped safely.

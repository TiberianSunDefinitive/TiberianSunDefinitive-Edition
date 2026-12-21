---
title: Add animation type default ZAdjust option
category: feature
release: 26.12.18
targets:
- type: key
  id: ZAdjust
  effect: added
---

Animation sections in `ART.INI` accept optional `ZAdjust=` (default `0`). Applied at creation only when the caller passes zero; nonzero caller offsets, `Next` chains and loaded saves keep their stored offset.

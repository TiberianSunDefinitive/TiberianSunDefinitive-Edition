---
title: Add configurable Tiberium and weed storage pip keys
category: feature
release: 26.12.18
targets:
- type: key
  id: PipIndex
  effect: added
- type: key
  id: PipDrawOrder
  effect: added
- type: key
  id: WeedPipIndex
  effect: added
---

Tiberium sections accept optional `PipIndex=` and `PipDrawOrder=`, and `[AudioVisual]` accepts optional `WeedPipIndex=` (default `1`), controlling storage pip frames and draw order on harvesters, refineries and silos. Defaults match the existing green/blue layout and tie-breaking rules.

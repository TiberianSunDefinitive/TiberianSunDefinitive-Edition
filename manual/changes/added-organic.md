---
title: Added Organic warhead classification override
category: feature
release: 26.12.18
targets:
- type: key
  id: Organic
  effect: added
---

Adds `Organic=` on warhead sections so mods can explicitly mark a warhead as organic or non-organic instead of relying on a `0%` steel armor modifier. Omitting the key preserves the stock derivation from the steel modifier.

---
title: Box select skips harvesters
category: feature
release: 26.11.11
targets:
- type: key
  id: BoxSelectSkipsHarvesters
  effect: added
---

A drag box or select-all-in-view leaves harvesters and Weed Eaters out when it also holds another unit. A box of harvesters alone selects them. The Interface options page has a row for it (`BoxSelectSkipsHarvesters` in `[Options]` of `SUN.INI`, on without the key).

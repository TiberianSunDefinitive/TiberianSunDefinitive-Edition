---
title: Added HarvesterPreferLastRefinery global rule
category: feature
release: 26.12.18
targets:
- type: key
  id: HarvesterPreferLastRefinery
  effect: added
---

Adds `[General] HarvesterPreferLastRefinery=` (default `no`) to optionally score ordinary harvester ring searches by `value * 100 - distance_to_last_refinery`. With the default `no`, stock harvester search order and weighted computer searches remain unchanged.

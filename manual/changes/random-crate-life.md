---
title: Random crates live longer, set by a rules key
category: fix
release: 26.12.13
targets:
- type: system
  id: crates
  effect: changed
- type: key
  id: CrateLifeScale
  effect: added
---

Release 26.12.10 meant random crates to stay 2.5 times as long as in Tiberian Sun, but its random draw took the integer form, so a crate lived only a quarter of that: 844 to 3376 ticks with `CrateRegen=3`, shorter than the original 1350 to 5400. The draw is fixed, and the life is now set by `[CrateRules] CrateLifeScale=`, which multiplies the original life of `CrateRegen` x 0.5 to 2 minutes. Without the key the life is the original one; the Definitive rules set `CrateLifeScale=1.25`, which gives 1688 to 6750 ticks, twice the life of 26.12.12.

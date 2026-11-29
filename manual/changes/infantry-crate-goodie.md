---
title: Add squad crates for opted-in infantry
category: feature
release: 0.1.0
targets:
- type: system
  id: crates
  effect: changed
---

`CrateGoodie=yes` is now read for infantry types. The Squad crate gives 1 to `Squad`'s data value (3 when unset) soldiers chosen from the owner's opted-in types, drawn in type-registry order with synchronized random numbers. The crate is active only in Sole Survivor modes; other modes still turn it into money. When no soldier can be placed, a mode with money disabled gives a heal instead of money.

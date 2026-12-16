---
title: Delivered transports finish unloading
category: fix
release: 26.12.17
targets:
- type: key
  id: IsDropship
  effect: changed
---

A vehicle delivered by a support power no longer gives up for a minute when its passengers have no room to get out. It asks idle allied units beside it to move and tries again each second. An unloading transport also tries its other sides when the first one refuses a passenger, and an attempt beside a bridge no longer leaves the game in its map-loading state.

A tunnelling vehicle with [`IsDropship=yes`](/keys/isdropship/) that a support power delivered now digs itself back in after unloading.

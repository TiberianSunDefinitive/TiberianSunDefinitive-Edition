---
title: Let an aircraft type hover in place after a move
category: feature
release: 26.12.2
targets:
- type: key
  id: HoverInPlace
  effect: added
- type: system
  id: aircraft-operations
  effect: changed
---

An armed aircraft type with `HoverInPlace=yes` stops in the air where a move order ends instead of landing there,
and guards from that spot: it attacks what comes in range and then holds its height again. It flies home to rearm
once its ammunition is spent. An order to a pad or repair bay still lands it there. The default is `no`, and no
stock aircraft sets it. Saves carry the key.

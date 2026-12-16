---
title: Build cards show the name in capitals on up to two lines, without percentage or price
category: feature
release: 26.12.17
targets:
- type: system
  id: v2-hud
  effect: changed
---

The cards of the build sidebar are quieter. While an item is being built there is no percentage plate on the picture: the house-colour curtain, the progress line and the bar along the foot of the card still show how far it is. HOLD and READY keep their plates. The price chip is gone from the picture; the price and build time are in the tooltip that shows after a short hover, and the count chip ("x2") stays.

With sidebar text on, the name is written in capitals, right-aligned inside the card. A name that fits is on one line (18 units, shrunk to 16); a longer name is broken at a space into two lines of about 15 units, as even as the words allow, and shrinks down to 12 units if it must. It no longer scrolls. A single word wider than the card is cut at the card's edge at the smallest size. Only drawing changes: what can be built, costs and queues are unchanged.

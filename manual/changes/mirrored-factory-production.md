---
title: Select several factories to mirror their production
category: feature
release: 26.11.17
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

With "Multiple build queues" on, selecting two or more of your own barracks, or two or more of your own war factories, and nothing else, shows that kind's tab with all their queue chips lit, and every production order you give goes to each of their queues: a click orders one item on each (each pays for its own), a right click holds or cancels the matching item in each, and the cameo shows the total count and the progress of the furthest-along queue. A queue that cannot take the order skips it. Selecting anything else ends the mirroring and each factory carries on alone. Construction yards and helipads are not mirrored. The selection is not saved and no save stamp is taken; the orders travel as ordinary events, so the simulation changes only through those orders, in the same order on every machine.

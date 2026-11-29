---
title: Aircraft keep one queue, however many helipads
category: feature
release: 26.11.14
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

With the "Multiple build queues" rule on, a house has one aircraft queue however many helipads it owns, as it did before the rule. A helipad no longer takes a queue number, shows no number on the building and has no chip on the sidebar. The chips on the Vehicles and aircraft tab number the war factories only, and the aircraft cameos on that tab always use the one aircraft queue, whichever war factory chip is selected. A finished aircraft leaves from a helipad with no aircraft in contact, or flies in from the map edge when every pad is busy, and several helipads shorten the aircraft queue through `MultipleFactory` again.

This changes the simulation under the Definitive rules and takes no new save stamp. A save from 26.11.7 or later that holds several aircraft queues or helipad numbers loads: a finished aircraft leaves, the item in progress on the lowest-numbered queue stays with its progress, the in-progress items of the other queues are refunded in full and their orders are queued behind it, and the helipad numbers are cleared. A BUILD_QUEUE event that names an aircraft queue is refused. The network build id changes with the release, so builds with and without this change do not meet.

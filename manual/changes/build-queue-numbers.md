---
title: Each factory owns its build queue, with no primary and no limit of four
category: feature
release: 26.11.7
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

With the "Multiple build queues" rule on, a factory building now owns its queue for as long as it stands. A new construction yard, barracks, war factory or helipad takes the lowest free queue number of its kind, and the number is never changed when another factory is lost or sold, so queue 3 stays with the same building. Losing a factory cancels and refunds its queue only. A vehicle, infantry unit or aircraft leaves from the building of the queue that built it and from no other; when that building is switched off, the unit waits until it is on again or `HeldUnitTimeout` refunds it, and an aircraft whose helipad is occupied flies in from the map edge. Numbers are counted per kind, as the sidebar tabs are: the Vehicles tab lists war factory queues and helipad queues together.

There is no primary factory any more under the rule: the primary cursor, the Primary command and its `P` key, the voice and the "PRIMARY" mark are gone, and no production decision reads one.

The limit of four queues is gone. A house holds up to 24 queues per kind. The sidebar shows a tab for every queue of the current tab, six to a row, and adds rows as the queues grow. Double-clicking a queue's number centres the camera on its factory building; a single click still selects the queue.

Each factory building shows its queue number on the building, drawn with its other overlays, to its owner, the owner's allies and observers.

This changes the simulation under the Definitive rules and takes save stamp 0x000238, which saves the number on each factory building and widens the queue arrays. Older saves still load: they hold four queues per kind and no numbers, and the numbers are bound again by the old rule, the primary factory first and the other buildings in the order the game holds them. The BUILD_QUEUE event keeps its old value for queues below 16. With the rule off nothing changes. This record supersedes the 26.11.5 record, A build queue for each factory, on by default, where it gives queue 1 to the primary factory and the other queues to the remaining buildings by position.

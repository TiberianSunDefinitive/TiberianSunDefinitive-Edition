---
key: StuckSeconds
scope: horde-defence
label: "Horde soldiers and vehicles"
when_omitted:
  kind: value
  value: "40"
---

Read from `[HordeDefence]`, held between 5 and 3600. A horde soldier or vehicle that moved fewer than `StuckCells` cells in this many seconds while out of reach of its target is sent again by another route: at the nearest player structure it can still reach, else back to the queue to come in again. Stuck once more, it is removed, so a level always ends.

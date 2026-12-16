---
key: StuckSeconds
scope: horde-defence
label: "Horde soldiers and vehicles"
when_omitted:
  kind: value
  value: "40"
---

Read from `[HordeDefence]`, held between 5 and 3600. A horde soldier or vehicle that moved fewer than `StuckCells` cells in this many seconds while out of reach of its target is sent again by another route: at the nearest player structure it can still reach, else back to the queue to come in again. Stuck once more, it is removed, so a level always ends. When more than one player defends (`LeashCells`), a unit in reach of its target counts as stuck too when that target has not lost strength in this many seconds, for example a structure the computer repairs as fast as it is hit. A medic with nobody to treat stays with its group while an armed soldier of that group lives; after that it counts as stuck while it stands without treating a wounded soldier that can fight. A group is the soldiers one entry lets in at a time, or one dropship brings; vehicles belong to none. An engineer with no structure it can capture stays the same way. An engineer that has one is sent at another structure it can capture the first time it stands still for this long, and removed the second time, or at once when it can walk to none.

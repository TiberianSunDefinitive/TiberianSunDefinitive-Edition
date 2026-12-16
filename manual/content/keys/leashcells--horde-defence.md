---
key: LeashCells
scope: horde-defence
label: "Horde soldiers and vehicles"
see_also: [StuckSeconds]
when_omitted:
  kind: value
  value: "10"
---

Read from `[HordeDefence]`, held between 1 and 100. Used only when more than one player defends. A horde soldier or vehicle leaves its group's march only for a player unit or structure within this many cells of itself, and turns back to its group's target, or to the nearest player structure when it has none, once that target is destroyed or more than this many cells away. A target that fires on it from further away may still be answered. A horde medic marches on its group's target too and treats only wounded horde soldiers within this many cells of itself; an engineer goes for the nearest structure it can capture, whatever the distance. With one defending player it has no effect.

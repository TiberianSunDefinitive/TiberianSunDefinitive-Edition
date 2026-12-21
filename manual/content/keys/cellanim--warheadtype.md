---
key: CellAnim
scope: warheadtype
label: Warhead blast cell animation list
summary: Animation types picked at random when a warhead explosion spawns a cell animation.
see_also: [CellAnimChance, CellAnimPercentAtMax, CellSpread]
when_omitted:
  kind: computed
  note: Falls back to [AudioVisual] OnFire when CellAnimChance triggers and this list is empty.
---

On a warhead type, lists candidate `AnimType` entries chosen uniformly at random on each affected cell where `CellAnimChance` succeeds. An empty list falls back to `[AudioVisual] OnFire`; if both lists are empty, no random roll runs for the animation.

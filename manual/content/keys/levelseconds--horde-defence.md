---
key: LevelSeconds
scope: horde-defence
label: "Continuous level length"
see_also: [Continuous, ClearedSeconds]
when_omitted:
  kind: value
  value: "75"
---

Read from `[HordeDefence]`, held between 10 and 3600. With [`Continuous=yes`](/keys/continuous/), the number of seconds from one level's start to the next, whatever is left of the level; the EVA warning comes the usual time before it, and the tracker shows the time left beside the enemy count. It runs on the modes' clock: wall time in a skirmish, counted in frames in a network game. Without `Continuous=yes` it has no effect.

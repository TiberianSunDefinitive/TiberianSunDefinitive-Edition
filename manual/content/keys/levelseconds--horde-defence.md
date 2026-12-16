---
key: LevelSeconds
scope: horde-defence
label: "Continuous level length"
see_also: [Continuous, ClearedSeconds]
when_omitted:
  kind: value
  value: "75"
---

Read from `[HordeDefence]`, held between 10 and 3600. With [`Continuous=yes`](/keys/continuous/), the number of seconds from one level's start to the next, whatever is left of the level; the EVA warning comes the usual time before it, and the tracker shows the time left beside the enemy count. It counts game time, 15 game frames to the second, in skirmish and network games alike: a faster game speed brings the next level sooner, and a paused game holds it. Without `Continuous=yes` it has no effect.

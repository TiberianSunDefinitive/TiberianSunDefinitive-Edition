---
key: ClearedSeconds
scope: horde-defence
label: "Next level after a cleared field"
see_also: [Continuous, LevelSeconds]
when_omitted:
  kind: value
  value: "10"
---

Read from `[HordeDefence]`, held between 0 and 3600. With [`Continuous=yes`](/keys/continuous/), once no horde soldier or vehicle is alive or still queued, the next level starts at most this many seconds later; if [`LevelSeconds`](/keys/levelseconds/) would bring it sooner, that time stands. `0` starts the next level as soon as the field is clear. Without `Continuous=yes` it has no effect.

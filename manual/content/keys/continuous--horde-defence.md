---
key: Continuous
scope: horde-defence
label: "Continuous Horde Defence"
see_also: [LevelSeconds, ClearedSeconds]
when_omitted:
  kind: value
  value: "no"
---

Read from `[HordeDefence]` in the mode's rules files. With `yes`, levels do not wait for the last soldier: after the build-up a new level starts every [`LevelSeconds`](/keys/levelseconds/), and the soldiers and vehicles of the earlier levels that are still alive or queued stay in play and join the new level's queue. There are no rests and no Send Now, every level start pays for the level held and applies the tech step, and the match is always Endless: the setup screen shows Endless for the level count and does not change it. `HORDECONT.INI` sets it for a mode whose `Rules=` reads it after `HORDE.INI`. It changes the simulation, so every player in a match needs the same rules.

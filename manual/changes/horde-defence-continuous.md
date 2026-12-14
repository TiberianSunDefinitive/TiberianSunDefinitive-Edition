---
title: Add continuous Horde Defence, where levels come on a clock and overlap
category: feature
release: 26.12.14
targets:
- type: key
  id: Continuous
  effect: added
- type: key
  id: LevelSeconds
  effect: added
- type: key
  id: ClearedSeconds
  effect: added
---

Horde Defence can run continuously. With `Continuous=yes` in `[HordeDefence]`, levels do not wait for the last soldier: after the build-up a new level starts every `LevelSeconds=` (10 to 3600, default 75), and whatever is left of the earlier levels, alive or still queued, stays in the field and joins the new level's queue. Once no horde soldier or vehicle is left alive or queued, the next level comes at most `ClearedSeconds=` later (0 to 3600, default 10). There are no rests and no Send Now, and the match is always Endless: the lobby's level choice shows Endless and cannot be changed. Each level start pays for the level held and applies the tech step, as a cleared level does in the classic mode. The tracker shows the time to the next level beside the enemies left. The clock is the modes' clock: wall time in skirmish, counted in frames in network games. The keys are read from the mode's rules files, so a mode entry in `MODES.INI` whose `Rules=` adds `HORDECONT.INI` after `HORDE.INI` plays this way; `HORDECONT.INI` sets a five-minute build-up and a level every 75 seconds.

The debug log now names every tech level change in both Horde modes.

---
title: An announcer line cut off by switching away is spoken again
category: fix
release: 26.12.13
targets:
- type: system
  id: audio-options
  effect: changed
---

Switching to another window stops every sound, and an EVA or CABAL line that was being spoken was lost with the rest. The line is now spoken again from its start when you come back, ahead of any line that was waiting, once: if you switch away again during the repeat, it is not repeated a second time. Nothing is repeated when the match ended while you were away, or when the line had already been said to the end and only its silent tail was left.

The level dip under an announcer line now works out where the voice is heard on a sound thread instead of the game thread, so the start of a long line or of a mission briefing voice no longer holds the game up for a millisecond or more. For the few hundredths of a second this takes, the line dips the level for as long as it plays, as all lines did before 26.12.13.

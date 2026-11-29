---
title: Add shuffle and repeat buttons to the music player
category: feature
release: 0.2.8
targets:
- type: system
  id: audio-options
  effect: changed
---

The music player on the Audio page has a shuffle button and a repeat button beside its transport controls. Repeat cycles through all tracks (the default), one track and off; with repeat off, the music stops after the last track of the playlist. Next skips to another track whatever the repeat setting.

Both settings are kept between sessions: `[Audio] IsScoreShuffle` and `[Audio] ScoreRepeatMode` (0 off, 1 all tracks, 2 one track) in `SUN.INI`. An existing `IsScoreRepeat=yes` reads as one track.

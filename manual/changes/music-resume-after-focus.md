---
title: Music resumes where it was after switching away from the game
category: fix
release: 26.12.13
targets:
- type: system
  id: audio-options
  effect: changed
---

After switching to another window and back, an original score now carries on from where it stopped, at its normal volume. Two faults caused this. The original scores are .AUD files whose length came from hand-written values: the Ion Storm, score screen and map selection music had none, so they started over, and the others resumed at a slightly wrong place. The length is now read from each file's header. A score that did resume part way played much quieter and distorted, often until the track ended, because its decoder started from a cleared state; it now starts with the state the music has at that point. The same applies to the low-power pause and the music player's seek bar. The music player shows the corrected track lengths, for example 0:34 for Ion Storm instead of 0:00.

While the game is in the background the world, ambient and unit voice sounds now stop at once together with the music and the announcer, instead of sometimes looping on until the game came back.

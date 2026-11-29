---
title: Separate volume slider for the income tick
category: feature
release: 0.2.0
targets:
- type: system
  id: audio-options
  effect: changed
---

The Audio page of the options screen has an Income tick slider for the sound the money counter makes when credits
go up or down. It scales that tick on top of the Effects level, in steps of 5 percent, and 0 silences it.
`EffectsIncome` in the `[Audio]` section of `SUN.INI` stores it; without the key it is 100 percent, the level the
tick always had.

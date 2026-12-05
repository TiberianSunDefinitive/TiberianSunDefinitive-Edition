---
title: Let leaping vehicles cut past ramps and take light landing damage
category: feature
release: 26.12.3
targets:
- type: key
  id: CliffLeapDamage
  effect: added
- type: format
  id: save-games
  effect: changed
---

Under the Definitive rules an Attack Cycle or Cyborg Reaper also leaps a cliff when the ground route runs round by a
distant ramp and the leap saves at least 10 cells of driving; before, it leapt only when no ramp joined the two
levels. Each landing costs `CliffLeapDamage=` percent of full strength (default 2), taken like any other damage (a
landing that drops the vehicle into yellow or red health has the usual effects) but never the last point. Saves
carry the key.

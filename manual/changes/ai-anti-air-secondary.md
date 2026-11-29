---
title: Computer houses count anti-aircraft secondary weapons
category: balance
release: 26.11.3
targets:
- type: system
  id: ai-base-building
  effect: changed
- type: key
  id: AIAntiAirSecondWeapon
  effect: added
credit: [ZivDero, Rampastring]
---

Under the Definitive rules, the computer rates an object as an anti-aircraft threat by its second weapon when the first weapon cannot hit aircraft. This affects how a computer house stations new units and scores its base defence zones. `AIAntiAirSecondWeapon=no` in `[General]` restores the first-weapon rating. This changes the simulation under the Definitive rules.

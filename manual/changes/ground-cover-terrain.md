---
title: Let everything pass over terrain objects that fill no standing place
category: fix
release: 26.12.20
targets:
- type: key
  id: TemperateOccupationBits
  effect: changed
- type: key
  id: SnowOccupationBits
  effect: changed
---

A terrain object whose occupation bits are `0` still stopped vehicles and kept structures from being placed. It is ground cover now: vehicles and infantry pass over it, aircraft land on it, and a structure, wall or pavement built on its cell takes it away. No terrain type of the original game has the value `0`.

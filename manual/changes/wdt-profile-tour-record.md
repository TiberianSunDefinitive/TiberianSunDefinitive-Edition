---
title: Keep World Domination Tour progress in the player profile
category: feature
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

Tour progress is saved in `Profiles\<name>\WDT.INI` instead of the shared
`WDTHist.ini`, so each profile has its own tour. One record covers both
continents. A profile's first read imports the old `WDTHist.ini` entry, and
each continent's front is kept between visits.

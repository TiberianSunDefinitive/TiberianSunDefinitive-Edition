---
title: Firestorm missions change a team to the right next team again
category: fix
release: 26.12.17
targets:
- type: mission
  id: TMISSION_TEAMCHANGE
  effect: changed
- type: format
  id: teamtypes
  effect: changed
---

The teams this project added to `AI.INI` moved every team of a Firestorm map eight places down the list, and those maps name the next team of a script by its place. In Nod mission 2 the drugged civilians therefore joined a Tiberian fiend's team and stood about instead of dying once they had lured the life forms. An AI file can now list its added teams in `[TeamTypesAfterMap]`, and they are read after the map's own. Nod missions 1, 2 and 6 and GDI missions 5, 7 and 8 were affected. A save made before this release keeps the old order.

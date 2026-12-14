---
title: Computer players search the possible starts and pick their enemy from what they found
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

In skirmish and network matches under the Definitive rules, a computer player now keeps a record of its search and saves it with the game. Its scout visits the possible starts the map preview shows, nearest by ground first, then on from where it stands; a second scout takes the starts the other way round while more than three are unchecked. A start counts as empty only after a sensor has seen it, or a unit that walls do not block has seen it clearly while no enemy can be, as far as the match setup shows, a side that hides bases under a stealth generator; a ground unit that passes and sees nothing leaves it unconfirmed, and an enemy wall seen near a start, a shot from near it or a looker killed near it marks it as probably taken. When every start has been checked and nobody was found, the computer starts the round again. Once it has found a base it looks at it again every two to three game minutes from outside the reach of the defences it has seen there, and a base whose buildings disappear without being seen destroyed still counts as found.

The computer now picks its enemy from what it has found: before it finds anyone it no longer knows which enemy base is nearest, and once it has found bases it turns to the owner of the nearest one. Before, it picked the enemy whose real base was nearest, seen or not. A computer player beyond the sixteen players whose sight the game tracks is no longer told where everything is. Campaign missions, Sole Survivor, Disc Arena, Orbital Drop and Horde Defence keep their previous behaviour. This changes the simulation under the Definitive rules.

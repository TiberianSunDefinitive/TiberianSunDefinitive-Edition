---
title: Named commanders fight the World Domination Tour's battles
category: feature
release: 26.12.17
targets:
- type: system
  id: world-domination
  effect: changed
- type: key
  id: RememberHabits
  effect: changed
---

Every tour territory now has a named GDI commander, a named Nod commander and a playing style, from
`CommanderGDI=`, `CommanderNod=` and `Style=` in its `WDTRULES.INI` section. A battle seats the commander of the
other side against the player, playing that style; a two-against-two battle adds the next commander of that side as
the second enemy and the territory's commander of the player's own side as the ally. The territory panel of the tour
screen names the opposing commanders and their style. Tour battles now count as skirmishes for the commanders'
memory: with "Computers remember your habits" on, they read and update `COMMANDERS.INI` as a skirmish does, and the
score screen notes what the commanders saw.

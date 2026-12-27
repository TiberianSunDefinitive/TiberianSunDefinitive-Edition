---
title: The random map page says what a map got and keeps your settings
category: fix
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

The random map page shows how many tech structures and veinholes a map really
has beside the number asked for, when the two differ: a crowded map takes
fewer, and a mirrored map takes veinholes in pairs or fours. The Ion storms box
is greyed where it does nothing, which is everywhere but on Mutated maps and
while the match option for ion storms decides. A typed seed also counts when
GENERATE or PLAY is pressed. After a saved map is loaded, the number of players
picks the symmetry again. The symmetry label also warns of 4-way maps with 2 or
6 players, where two starts mirror only each other. A match without Firestorm
no longer clears the veinholes, Tiberium life, ion storm and day and night
settings. SURPRISE sets Tiberium life to off or to the amount its box stands
for.

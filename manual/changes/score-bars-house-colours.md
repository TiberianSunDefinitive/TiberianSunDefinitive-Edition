---
title: Score screen bars take each player's house colour
category: fix
release: 26.12.13
targets:
- type: system
  id: multiplayer-score-screen
  effect: changed
---

In a one-against-one result the comparison bars on the summary page were drawn in each side's
faction colour, so two GDI players, or two Nod players, got bars of the same colour. Each set of
bars now takes that player's house colour, the colour the table, leaderboard and graph already use.

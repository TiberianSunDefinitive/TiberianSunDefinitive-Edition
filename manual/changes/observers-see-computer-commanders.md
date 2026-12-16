---
title: Observers see which houses are computers, and computers have commanders in every mode
category: feature
release: 26.12.17
targets:
- type: system
  id: observers
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
---

In the sidebar of an observer, or of a defeated player who has the whole map, a computer's row in the house list now says under its name that it is a computer, with its level and play style, for example "COMPUTER · HARD · TURTLE". The head says the same while that house is watched, and the hover text of the list and the house switcher carries it. Where a commander's full name does not fit, the head shows the surname, and the switcher's cells use the surname's first letters. A human's row is unchanged, and a playing player's sidebar shows none of it.

Computers now take a commander's name in every skirmish mode, Sole Survivor, Horde Defence, Orbital Drop and the disc arena included, and in matches against other machines, where every machine picks the same names from the match seed. The horde itself keeps its name. A commander appears twice only when a side seats more computers than it has commanders. A computer without a commander is named "Computer" instead of "Medium Enemy 1". Which matches the commanders remember habits from has not changed.

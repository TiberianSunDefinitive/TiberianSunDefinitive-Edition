---
title: Computer players decide from what they have seen
category: feature
release: 26.12.15
targets:
- type: system
  id: ai-team-production
  effect: changed
---

In skirmish and network matches, a computer player now decides from what its own units and its allies' units have seen, not from what the game knows about you. Its build choices that depend on what you own (such as anti-air once you own aircraft) wait until it has seen those units or buildings, so they can come later than before but never early. It no longer reads your power and money: it judges your power short when it sees your powered buildings go dark or sees a power plant destroyed, and your money from the refineries and silos it has seen. Its Ion Cannon fires where it last saw a unit, not where the unit has driven to since, and its attack teams go to that place rather than following a unit they cannot see. When you fire on it from the dark, it learns where the shot came from, not where your unit goes afterwards. Its missiles and its retreating teams weigh only the danger it has seen, and its limpet drones aim from the bases it has found. A start you fix in the match setup is known to it from the start, as it is to every player. It also keeps a short list of what it saw, with the places its scouts died, for later stages of the computer player to learn from. Campaign missions play as before.

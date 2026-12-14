---
title: Computer players learn from their own attacks, spend spare money and attack by a deadline
category: feature
release: 26.12.14
targets:
- type: system
  id: ai-team-production
  effect: changed
---

In skirmish and network matches, a computer player now keeps its own record of which kinds of attack team work, starting afresh each match, instead of sharing one record with every other computer that never changed in practice. An attack team counts as a success when it destroyed more than it lost, measured by the value of the units and buildings on each side, and the computer then picks that kind of team a little more often (within the limits `AI.INI` gives each team). When a computer has more than 2,000 credits above the least it has held so far in the match while a factory stands idle (so its starting money never counts, but money that piles up later does), it raises its next team sooner, down to one team every 225 game frames at 8,000 spare credits or more, and while rich it picks fewer cheap teams. Each style and level now has a deadline for its first attack wave (from about 6,000 frames for a Hard Rusher to 27,000 for an Easy Urbanist; in Siege counted from the end of the truce): when it passes without an attack, the teams being raised leave together, or, with none, its free armed units go to where it believes your base is. Campaign missions play as before.

---
title: Spread the Definitive computer levels apart
category: balance
release: 0.2.1
targets:
- type: system
  id: difficulty
  effect: changed
- type: system
  id: ai-team-production
  effect: changed
---

In the Definitive rules an Easy computer now starts on the player's money, a
Medium one with 50% more and a Hard one with 150% more (it was 100%, 200% and
250%). The harder the level, the sooner a computer that has not been attacked
picks an enemy, and Hard and Medium need two defence teams before their first
attack while Easy needs three (it was four, three and two). Hard should now
attack first and Easy last.

Computers no longer ally with each other against the human players when one of
them is defeated or when a human forms an alliance.

Easy attack teams of one unit now field two (except the Mammoth Mk II and the
mutant hijacker, which a side can own only one of), and Easy attack teams no
longer ignore fire on their way to the target. Four harvester-raid AI triggers that
could never fire now can, and the computer no longer orders a replacement
construction vehicle while it still has two or more construction yards.

These changes also reach campaign missions in which the computer builds AI
teams. In Secure Crash Site, Capture Umagon, Blackout and NOD 07 the
computer's own AI attack teams now come on Medium and Hard instead of Easy.
Classic and CnCNet keep the original values.

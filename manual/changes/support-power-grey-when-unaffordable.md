---
title: Grey out a charged support power the player cannot afford
category: feature
release: 26.11.17
targets:
- type: system
  id: superweapons
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

A support power that has finished charging but costs more credits than the player has is greyed out on both the new HUD and the classic sidebar. Its cost shows in red, the tooltip and the classic caption read "Insufficient funds", and clicking it speaks the insufficient funds line and arms no targeting cursor. It becomes ready again as soon as the credits reach the cost, without a second ready announcement or flash for the same charge. An order for an unaffordable power is refused by the simulation on every machine, for any power with a cost.

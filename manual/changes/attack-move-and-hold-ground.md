---
title: Add attack-move and hold ground orders to the command bar
category: feature
release: 0.2.1
targets:
- type: command
  id: AttackMove
  effect: added
- type: command
  id: HoldGround
  effect: added
- type: system
  id: target-selection
  effect: changed
---

Under the Definitive rules the command bar gains two order buttons after Deploy, with the
same commands on Alt+A and Alt+H. Attack-move puts the next map click in a mode that sends
the armed vehicles and infantry of the selection on a patrol to that spot, fighting enemy
units and structures on the way; with `[General] PatrolGuardsOnArrival=yes` a player's
patrol that has nowhere left to go now guards where it stops instead of standing passive.
Hold ground sends the `[Sticky]` mission; with `[General] StickyTakesOrders=yes` a player's
unit on that mission starts its next order instead of staying on it. Both are refused on the Classic and CnCNet rules,
where the buttons are not shown. The bar's unclickable move toggle is removed. Alt+letter
keys no longer play the Windows error sound in a match. The project version is 0.2.1, so
LAN and CnCNet games refuse 0.2.0 builds.

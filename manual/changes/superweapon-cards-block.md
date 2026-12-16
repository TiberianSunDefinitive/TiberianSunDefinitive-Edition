---
title: Collapse the superweapon cards that are not ready
category: feature
release: 26.12.17
targets:
- type: command
  id: Superweapon1
  effect: changed
- type: command
  id: Superweapon2
  effect: changed
- type: command
  id: Superweapon3
  effect: changed
- type: command
  id: Superweapon4
  effect: changed
- type: system
  id: v2-hud
  effect: changed
---

The superweapon cards stand in a block centred on the battlefield's left edge, four to a row with the second row above the first. Only the ready cards and the one being aimed are shown; the others slide into the edge. A button beside the cards counts the hidden ones, and a click on it shows or hides them. A hidden card comes out when it becomes ready. With flashes reduced, cards move at once instead of sliding.

`Superweapon1` to `Superweapon4` now count only the cards shown, and each ready or charging card carries its number, so a key never fires a hidden card. The card being aimed has a white edge, unless it is ready or active.

---
title: Order lines stay on their units
category: fix
release: 26.12.21
targets:
- type: system
  id: action-lines
  effect: changed
---

Target and movement lines, the target laser, an observer's attack lines and the threat sensor's lines start and end where a moving unit is drawn, in the middle of its model, and follow it without steps at every zoom. They used the unit's place at the last game tick, in whole map pixels, and the target line ran ahead of a moving target; at a zoom of four it jumped beside a unit that glides.

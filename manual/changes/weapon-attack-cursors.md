---
title: Add CursorAttack and CursorStayAttack weapon cursor overrides
category: feature
release: 26.12.18
targets:
- type: key
  id: CursorAttack
  effect: added
- type: key
  id: CursorStayAttack
  effect: added
---

Weapon types accept presentation-only `CursorAttack=` and `CursorStayAttack=` action names in `RULES.INI`. `DisplayClass::Mouse_Left_Up` selects the active weapon with `What_Weapon_Should_I_Use` and resolves custom normal or in-range cursors outside empty shroud without changing `What_Action`, `Mouse_Left_Release`, saves, or CRCs.

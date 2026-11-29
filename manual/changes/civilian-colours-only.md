---
title: Give random paint colours to unarmed civilians only
category: fix
release: 0.2.39
targets:
- type: system
  id: rendering
  effect: changed
---

Only unarmed civilians take a paint colour of their own in place of the neutral house colour: infantry with `Civilian=yes` and unarmed vehicles with `Commandeerable=yes`, plus train cars. Mutants, armed units and any other soldier or vehicle that belongs to a neutral or special house keep the house colour. The colour is chosen from the object's ID, so it does not use the synchronised random numbers and does not change a save.

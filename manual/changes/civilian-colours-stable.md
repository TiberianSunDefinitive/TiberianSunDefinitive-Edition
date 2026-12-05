---
title: Civilian vehicles keep their colours when the rules grow
category: fix
release: 26.12.2
targets:
- type: system
  id: rendering
  effect: changed
---

Release 26.12.1 repainted the civilian cars, buses, vans and trains on many maps (the yellow bus in the mutants village turned pink), because its new Remove Pavement structure shifted the ID every object is numbered by, and the paint colour is picked from that ID. The colour now counts out the IDs the rules themselves use (every type, and the super weapons each house is given), so the 26.12.0 colours are back and a structure, unit or super weapon added to the rules later repaints nothing. Civilians are painted only on screen: the game itself and saved games are unchanged.

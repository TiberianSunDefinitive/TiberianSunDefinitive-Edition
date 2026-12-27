---
title: Leave nothing behind when a house is blown up
category: fix
release: 26.12.20
targets:
- type: action
  id: TACTION_HOUSE_DESTROY_ALL
  effect: changed
- type: system
  id: leaving-a-match
  effect: changed
---

When a house gives up or a trigger destroys it, none of its structures and soldiers is passed over. Before, one that came right after a structure or a soldier that withstood the blows could stay on the map, and during a delivered start that was every second soldier.

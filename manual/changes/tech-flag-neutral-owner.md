---
title: Fly the tech flag on tech structures with a neutral Owner=
category: fix
release: 26.11.4
targets:
- type: system
  id: rendering
  effect: changed
---

A capturable tech structure flies its holder's flag when its `Owner=` names only neutral or civilian houses, such as the Abandoned War Factory. Before, any `Owner=` hid the flag. Ordinary civilian buildings, bridge repair huts, military structures and types a faction builds still show none. The decision is read from the rules each time instead of being remembered across games.

---
title: Automatic ion storms no longer change after loading a game
category: fix
release: 26.12.13
targets:
- type: system
  id: ion-storms
  effect: changed
---

With **Ion Storms** on Auto, a map counts as a mutated land for ion storms by its crystal, swamp and blue mold ground only. Before, the Firestorm alien flora on the map counted too; flora can be destroyed during a match and the map is counted again after a load, so on a map near the threshold a loaded game could start or stop ion storms, and change its weather, unlike the game that was saved. The picture still counts the flora. This changes the simulation on maps whose flora decided the outcome.

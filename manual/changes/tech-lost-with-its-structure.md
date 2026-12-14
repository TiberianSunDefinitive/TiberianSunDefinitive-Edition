---
title: Losing the last structure an item needs takes the item away
category: fix
release: 26.12.13
targets:
- type: system
  id: production
  effect: changed
- type: key
  id: PrerequisitesRevoke
  effect: added
---

Under the Definitive rules, a player who no longer owns any structure that an item needs (its `Prerequisite=` list: a Tech Center, a radar, a factory group, a Mutant Hovel) loses that item. The cameo leaves the sidebar and the command bar, a new order for it is refused, and the factories drop it: queued orders leave the queue, and the item in production, or a finished structure waiting for placement, is cancelled with its money returned, as when its factory is lost. It does not matter whether the structure was destroyed, sold or captured. Owning one structure of the type is enough, so losing one of two changes nothing, and building the structure again brings the items back. Units and structures that already exist are kept. An offline or unpowered structure still counts as owned. Computer houses keep the original rule and build without prerequisites. Before, every item stayed on offer after the loss and could still be ordered and finished, as in the original game. `PrerequisitesRevoke=no` in `[General]` restores that. This changes the simulation under the Definitive rules.

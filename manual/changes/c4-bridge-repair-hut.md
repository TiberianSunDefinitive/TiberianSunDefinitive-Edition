---
title: C4 on a bridge repair hut destroys its bridge
category: feature
release: 0.2.38
targets:
- type: system
  id: capture
  effect: changed
---

Infantry that carry C4 (`C4=yes`, such as the Ghost Stalker and the Cyborg Commando) can plant
it on a bridge repair hut. When the charge goes off, the nearest bridge comes down through the
same collapse code as a bridge shot down in combat, so units on the deck are lost and the
destruction triggers run. The hut itself survives, so an Engineer can repair the bridge
afterwards. The sabotage cursor shows over a repair hut without holding the force-fire key.

---
title: Offer the base-attacked event to every tag on a house list
category: fix
release: 26.12.17
targets:
- type: system
  id: trigger-springing
  effect: changed
credit: [ZivDero]
---

When a house's base was attacked and a tag on that house's list fired and left the list, the tag after it missed the event for that attack. Each tag on the list is now offered the event once. The pass made every frame already worked this way.

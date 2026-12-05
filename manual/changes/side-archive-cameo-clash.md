---
title: The Service Depot cameo shows correctly to a Nod player
category: fix
release: 26.12.1
targets:
- type: system
  id: sidebar
  effect: changed
---

The Nod sidebar archive holds an unrelated 217 x 181 picture under the Service Depot's cameo name, `FIXICON.SHP`. A Nod player who could build the Service Depot (through Social Engineering) saw that picture stretched over the whole card, with no name and no price. A cameo that is not 64 x 48 is now read from whichever side archive holds a cameo-sized copy.

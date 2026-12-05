---
title: Refuse support drops on bridges, slopes a tunnel cannot surface on and cramped pockets
category: fix
release: 26.12.2
targets:
- type: system
  id: superweapons
  effect: changed
---

A support drop now checks more of the ground before it is paid for. The transport never sets down on a bridge cell, where the deck and the ground under it are different levels. A tunnelling transport (the Subterranean APC drop) needs flat ground whose tile allows burrowing, with no tree or structure, as it does when it surfaces: on a slope or a tile that does not allow burrowing it is refused with "No open ground to surface on". Before, it was sent anyway and had to dig on to another spot, and was destroyed when it found none. The landing cell also needs room around it for the whole payload, one cell for each vehicle and one for every five infantry, joined to it on the ground: a narrow canyon with an open run is fine, a pocket walled in by cliffs too small to unload is refused. A seeding run counts only ground inside the play area. Water, cliffs and the hidden border past the map's edge were already refused.

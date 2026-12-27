---
title: Give a name on the local network to one player at a time
category: fix
release: 26.12.20
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

In the local network lobby a name belongs to the first computer heard using it, and a newcomer under the same name gets two digits added. A room with a password takes only guests who know it, and the password is no longer sent over the network. A game that does not answer is given up after 15 seconds, and a guest who has heard nothing from the host for 15 seconds leaves the room.

This version and older ones do not see each other in the local network lobby; the lobby says once when another version is there.

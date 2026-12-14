---
title: Keep the CnCNet connection while hosting, alt-tabbed or between screens
category: fix
release: 26.12.13
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

The connection to CnCNet dropped some 15 seconds after hosting a room, and could time out while the game was in the background. Lines to the server now go out in a burst of at most five and then one every two seconds, the rate GameSurge accepts, and a room's options, players, relay, ready and game list lines still waiting to be sent are replaced by newer ones instead of queueing up. Server pings are answered at once by the connection's own thread, also while the game window is in the background. With **Stay connected outside the lobby** on, leaving the CnCNet screen from inside a room now leaves the room at once (the lines still waiting for that room are dropped) and keeps the connection, as it already did from the lobby. When the connection ends, the debug log says why: `CnCNet: server error: <text>`, `CnCNet: the server closed the connection` or `CnCNet: connection lost (socket error N)`.

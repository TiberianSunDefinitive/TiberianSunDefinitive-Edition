---
title: CnCNet lobby channel switching debounced and server throttle/errors handled
category: fix
release: 0.2.38
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

Switching chat lobbies beside the CnCNet game list now waits briefly before sending `JOIN` so stepping past channels does not flood the IRC server, flushes switches made while signing in once online, and uses case-insensitive nick matching when confirming channel joins and user lists.

Server `439` target-change throttling now shows a countdown (`WAITING NS`) and retries automatically, and join errors (`403`, `405`, `437`, `471`–`480`) report the failure (`CANNOT JOIN`) instead of leaving the lobby stuck at `JOINING`.

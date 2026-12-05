---
title: Retire the XWIS lobby
category: feature
release: 26.12.0
targets:
- type: system
  id: xwis-lobby
  effect: removed
- type: key
  id: AllowUnfinishedSteps
  effect: removed
- type: key
  id: ChatHost
  effect: removed
- type: key
  id: ChatPort
  effect: removed
- type: key
  id: RegisterUrl
  effect: removed
- type: key
  id: RememberSignIn
  effect: removed
- type: key
  id: ServerListHost
  effect: removed
- type: key
  id: ServerListPort
  effect: removed
---

The multiplayer menu no longer offers Online XWIS, and Options, Online no longer has the XWIS
rows. The `[XWIS]` keys in `sun.ini` are ignored. Online play is on CnCNet and the local network,
which are unchanged.

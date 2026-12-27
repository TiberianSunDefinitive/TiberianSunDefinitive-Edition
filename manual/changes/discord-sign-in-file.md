---
title: Keep the Discord sign-in for one Windows account
category: fix
release: 26.12.20
targets:
- type: system
  id: cncnet-lobby
  effect: changed
- type: system
  id: v2-shell
  effect: changed
---

The saved Discord sign-in opens only for the Windows account that made it, on the same computer. A game folder copied to another account or computer starts signed out, and **CONNECT DISCORD** signs in there. A sign-in saved by an earlier version is taken over.

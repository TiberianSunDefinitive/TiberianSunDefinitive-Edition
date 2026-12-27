---
title: Open the out-of-sync dialog when two machines agree
category: fix
release: 26.12.20
targets:
- type: system
  id: out-of-sync-recovery
  effect: changed
---

With three or more machines the out-of-sync dialog opens only when two of them name the same player, or, with exactly three, when two have named each other for five seconds. A difference that only one machine finds leaves a report, and the match goes on. A waiting dialog closes after ten seconds when the master's has not opened, and the master's when nobody else's has.

Continue removes the players the master found out of sync, and what becomes of their bases is settled as for any player who leaves. After a game is loaded in a running match the network timings start as they do in every match, and the checksums are compared again from 256 frames after the load.

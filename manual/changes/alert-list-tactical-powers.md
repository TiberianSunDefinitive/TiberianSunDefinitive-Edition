---
title: Keep Drop Pods and the EM Pulse out of the super weapon alert list
category: feature
release: 26.11.17
targets:
- type: key
  id: ShowInAlertList
  effect: added
---

A super weapon type takes `ShowInAlertList=`, default `yes`. With `no`, the weapon is left out of the super weapon watch (the panel of rivals' charging and ready weapons, for a player and for an observer), its "READY" notice and announcement, and the enemy charging and launch announcements. The weapon still charges, shows on its owner's sidebar and HUD buttons with its own timer, and fires as before. The key is display only: it is not saved, not part of the match checksum, and no AI or game rule reads it.

`YRPARITY.INI` sets it to `no` for `[DropPodSpecial]` and `[EMPulseSpecial]`, so the drop pods and the EM pulse count as tactical powers. Support powers (`SupportPower=yes`) were never listed and still are not.

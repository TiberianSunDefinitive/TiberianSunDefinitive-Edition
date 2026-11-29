---
title: Lock Orbital Drop lobby seats to GDI and make its super weapon crate drop pods
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
- type: system
  id: crates
  effect: changed
---

With Orbital Drop picked, the skirmish setup, the LAN lobby and the CnCNet room show every seat,
human and computer, as GDI, and the side column reads "SIDE · GDI ONLY". A seat's own choice is
kept underneath: picking another mode shows it again. The local player can still switch to
watching where the lobby offers it. The match already seated everyone on GDI; this makes the
lobby say so.

In Orbital Drop a crate that would give the ICBM gives a one-shot Drop Pod super weapon instead.
Only Firestorm rules define the drop pods, so in a Tiberian Sun match of the mode that crate gives
money. Other modes are unchanged.

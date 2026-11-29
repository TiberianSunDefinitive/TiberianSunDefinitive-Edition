---
title: Add a friendly fire option to the lobbies
category: feature
release: 26.11.24
targets:
- type: system
  id: friendly-fire
  effect: added
- type: format
  id: spawn-ini
  effect: changed
- type: format
  id: save-games
  effect: changed
---

The skirmish, LAN and CnCNet lobbies have a row "Friendly fire", on by default as before; an XWIS room always plays with it on. With it off, damage whose source belongs to the victim's own house or to an ally does nothing; damage with no source (Tiberium, veins, storms), healing and repair, and an object that destroys itself are unchanged. Campaign missions always have it on. The row is shared by every player in the match and is part of the match identity, so machines that disagree cannot start together; `spawn.ini` carries it as `FriendlyFire=` and saves carry it from save format 0x00023C (older saves load with it on). A game mode can fix it with `Force.FriendlyFire=`. See the Friendly fire page.

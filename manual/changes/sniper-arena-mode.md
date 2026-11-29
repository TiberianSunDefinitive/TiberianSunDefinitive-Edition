---
title: Add the Sniper Arena game mode and proximity uncloaking (prototype)
category: feature
release: 0.2.14
targets:
- type: system
  id: starting-forces
  effect: changed
---

Sniper Arena is a Disc Arena match with cloaked marksmen: every player is GDI with no base, and Umagon marksmen (100 strength, no armour, cloaked, one shot of their rifle kills) arrive by dropship, 4 at the start and then every 30 seconds up to 6 living. Each enemy marksman killed scores a point; the most points after 10 minutes wins.

Proximity uncloaking reveals a cloaked unit or soldier to a player who has a ground unit or soldier within `ProximityReveal=` cells of it while it moves, or within `ProximityRevealStill=` cells while it stands (`[General]`; code default 0, off). Revealed means treated as if on a cell that player's sensors cover: shown, targetable and on the radar. Only the Sniper Arena overlay sets them (3 and 1.5).

The mode is `[SniperArena]` in `MODES.INI`; its overlay `SNIPER.INI` holds the arena values in `[DiscArena]`, including the new `Title=` (the name the tracker and announcements use; default `Disc Arena`).
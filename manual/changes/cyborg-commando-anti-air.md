---
title: Let the Cyborg Commando fire at aircraft
category: feature
release: 26.11.12
targets:
- type: system
  id: target-selection
  effect: changed
---

In the Definitive rules the Nod Cyborg Commando's plasma cannon also hits aircraft and jumpjet infantry in flight. The cannon is a copy (`CyCannonAA`, projectile `ProtonBlastAA` with `AA=yes`) set in `YRPARITY.INI`; `rules.ini` is unchanged. Damage 120, rearm 50, range 7, speed, report and the plasma bolt's look are the same, and it still fires at ground targets. The plasma warhead does 246 to light armour (every aircraft except the Dropship, and jumpjet infantry) and 180 to the Dropship's heavy armour, so an Orca Fighter falls to one shot and a Banshee or Harpy to two. The Cyborg Commando has no elite weapon. No engine change was needed.

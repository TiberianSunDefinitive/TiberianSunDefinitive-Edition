---
title: Add a shrinking zone to Sole Survivor
category: feature
release: 26.11.19
targets:
- type: system
  id: crates
  effect: changed
---

Sole Survivor (one life) can play with a safe zone that starts as the whole map and shrinks in phases to nothing. Units and structures outside it are damaged and, after a kill time that shortens each phase, destroyed. The settings are in `SOLESURV.INI` `[ShrinkingZone]` (`ShrinkingZone=yes`, phase times, sizes, kill times and damage, and a preset that scales the times to the map and the players); the lobby has a "Shrinking zone" row, on by default. Crates are placed only inside the zone. The zone state is kept in saves (save format 0x00023B; older saves load with the zone off) and in the checksum, and the settings are part of the match hash. No other mode changes. See the Sole Survivor shrinking zone page.

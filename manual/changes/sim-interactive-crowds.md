---
title: Synced interactive urban pedestrian crowds in Definitive matches
category: feature
release: 26.12.20
targets:
- type: system
  id: rendering
  effect: changed
---

Urban maps in Definitive skirmish and multiplayer matches (and campaign missions that opt in via `[Weather]` or `[Basic] Crowds=Sparse|Rich`) now host deterministic, interactive pedestrian crowds (`SimCrowd`) without claiming cell occupancy or blocking military pathfinding:

- Pedestrians simulate in pure integer leptons with a private deterministic RNG stream, persist across save/load (save stamp `0x00026C`), and contribute to the match lockstep CRC while leaving Classic, CnCNet, WDT, non-urban, and opt-out (`Crowds=None`) CRCs unchanged.
- Weapons fire, explosions, force-fire (`Ctrl+Click`), Railgun beams, Sonic waves, moving crusher vehicles, raw Tiberium exposure, and the collapse of occupied shelters all inflict synced damage, ignition, flinging, zapping, squishing, or Tiberium melting (with synced neutral Visceroid mutation chance under Definitive rules).
- Synced civilians extrapolate 4× HD theater civilian sprites (including the 13-role Tokyo Blue-Zone profession and municipal roster matched to corporate, transit, retail, nightlife, campus, postal, industrial, utility, police, fire, and hospital districts) with `RenderInterp` frame smoothing, carry 3D isometric umbrellas in rain, wait at deterministic crosswalk cycles, evacuate into shelter before and during ion storms, show wounded health bars and profession-specific hover labels, track per-house collateral statistics, and record a deterministic emergency incident feed for municipal response units.
- Render-only ambient crowds (`GpuCrowds`) automatically subtract visible synced civilians from their local view budget so dense urban streets blend seamlessly without double-stacking.

---
title: Render-only urban pedestrian crowds react to combat, blasts, and heavy vehicles
category: feature
release: 26.12.20
targets:
- type: key
  id: CrowdDensity
  effect: added
- type: key
  id: Crowds
  effect: added
- type: system
  id: rendering
  effect: changed
---

City streets, sidewalks, plazas, and transit hubs in the GPU world view now host render-only pedestrian crowds:

- Pedestrians extrapolate procedurally from the theater's loaded unarmed civilian sprites (`CIV1`–`CIV3`, `CTECH`, or the 13-role Tokyo Blue-Zone civilian & municipal roster `TKCIV1`–`TKCIV7`, `TKPOST`, `TKCSTR`, `TKMANT`, `TKFIRE`, `TKPOLC`, `TKPARA` weighted by surrounding urban district architecture and time of day) with muted `CivilianPaint` coat variation, walk along sidewalks and urban hubs, open 3D isometric umbrellas during rain (while helmeted emergency and utility workers stay in waterproof gear), wait at active crosswalk signals, clear into shelter before and during ion storms, and scale with time of day and weather.
- Visible combat disturbances and explosions startle nearby pedestrians into sprinting for intact, un-garrisoned shelters and evict sheltered people if a building burns, drops below half health, is garrisoned, or collapses.
- Visible weapon blasts and moving crusher vehicles can fling, burn, zap, melt, or squish pedestrians with brief ground casualties and rate-limited spatial audio, without blocking military pathing or affecting simulation determinism, saves, or network sync.
- Controlled locally through the Video options menu (`Urban crowds`: `Off`, `Low`, `Standard`, `Dense`, stored in `[Video] CrowdDensity`, default `Standard`), with optional per-map `[Weather]` / `[Basic] Crowds=Auto|None|Sparse|Rich` overrides.

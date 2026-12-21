---
title: Terrain LightVisibility light setting
category: feature
release: 26.12.18
targets:
  - type: key
    id: LightVisibility
    scope: terraintype
    effect: added
---

Terrain types accept `LightVisibility` (default `5000`) to configure light emitted when `IsLightEnabled=yes` and both intensity and visibility are positive.

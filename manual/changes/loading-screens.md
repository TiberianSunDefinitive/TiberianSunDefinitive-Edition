---
title: Add [LoadingScreens] selection by house, screen size, and campaign map
category: feature
release: 26.12.18
targets:
- type: format
  id: ui-ini
  effect: changed
---

`UI.INI` and non-random campaign scenario files accept `[LoadingScreens]` entries with optional single-player and multiplayer progress-text coordinates. The selector chooses the largest fitting available layout, breaks ties with non-synchronized randomness, keeps `CustomLoadScreen` top precedence, and falls back to built-in art and coordinates when no custom entry qualifies.

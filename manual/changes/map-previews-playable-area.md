---
title: Map previews render only the playable area without borders or ruler ticks
category: fix
release: 26.12.4
targets:
- type: system
  id: map-visibility
  effect: changed
---

Map previews now crop to the centres of the outermost playable cells (`Edge_Box` of the playable
area, falling back only on tiny maps under two cells) and normalize waypoint markers against that
cropped rectangle in both the full-rendered and radar-color paths. While rendering a preview
snapshot, buildings, terrain objects, and overlays outside `LocalRect` are skipped while terrain
ground tiles remain seamless, and the top and left ruler tick marks are removed from
`Blit_Preview`. `PREVIEW_CACHE_VERSION` increases from `5` to `6` so stale cached `.pvw` previews
regenerate automatically.

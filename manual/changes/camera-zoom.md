---
title: Smooth camera zoom for observers and Definitive players
category: feature
release: 0.2.22
targets:
- type: key
  id: CameraZoom
  effect: added
- type: key
  id: CameraZoomStart
  effect: added
- type: key
  id: ZoomCloser
  effect: added
- type: command
  id: CameraZoomReset
  effect: added
- type: command
  id: ObserverZoomIn
  effect: changed
- type: command
  id: ObserverZoomOut
  effect: changed
---

The observer zoom is now a smooth camera zoom from 1x to 4x that never goes below 1x. The mouse wheel
over the battlefield zooms about the cursor, about 1.19 times per notch; keypad plus and minus step
about the centre and keypad star returns to 1x. Whole factors are point sampled; fractional ones use a
sharp bilinear filter. The interface stays at native size.

Players may zoom under the Definitive rules in skirmish, multiplayer and the campaign while
`[Options] CameraZoom` is on (the default). A mission's scripted zoom or input lock holds the view at
1x. `[Options] CameraZoomStart` picks the starting zoom: 0 automatic (1.5x on a frame at least 2160
pixels high, else 1x), then 1 to 4 for 1x, 1.25x, 1.5x and 2x. With `CameraZoom=no`, players have no
zoom and observers keep whole steps.

Positional sound follows the part of the map on screen. `[Listener] ZoomCloser` in `SPATIAL.INI`
(default 0.5) divides listener distances by the zoom to that power; 0 keeps the levels unchanged.
Classic and CnCNet players are unchanged.

---
key: SceneDensity
scope: client-settings
label: "Scene density when zoomed"
see_also: ["ZoomDetail"]
when_omitted:
  kind: value
  value: "Full"
---

Read from `[Video]` in `sun.ini`. With `Full`, while the camera zoom magnifies the battlefield, light, shadows, reflections, haze, weather, fog of war, the shroud's edge and the effects are worked out at the world picture's own detail. With `Map` they are worked out once per map pixel and enlarged with it. At normal zoom both look the same. When the graphics card has no room for the larger pictures, the game uses `Map` by itself and writes that to the log. Any other value counts as `Full`. It changes only what is drawn.

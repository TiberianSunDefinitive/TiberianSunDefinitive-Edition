---
title: Fire ground glows blend like the spotlight but keep their own shape
category: fix
release: 26.11.7
targets:
- type: key
  id: LightBlending
  effect: changed
---

Fires on burning buildings, Firestorm walls and laser fence spill now keep their own round falloff again, as before the Glow lights change, while still tinting the colour under them the way the light tower's spotlight does. The warm patch a ground fire stands in uses the same multiply-and-lift blend instead of a screen add. `Additive` keeps the classic screen add.

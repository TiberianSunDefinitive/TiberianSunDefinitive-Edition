---
title: The sky clouds no longer jump when a camera zoom settles
category: fix
release: 26.12.17
targets:
- type: system
  id: rendering
  effect: changed
---

The thin high cloud layer of the GPU world view jumped sideways by hundreds of pixels at the end of a zoom in, and at the start of a zoom out, while the battlefield under it stayed still. It now moves smoothly through the whole zoom, on small and large maps alike. At rest, at any zoom, it is drawn exactly where it was before. Cloud shadows and the other weather layers were not affected. Saves, replays and the simulation are untouched.

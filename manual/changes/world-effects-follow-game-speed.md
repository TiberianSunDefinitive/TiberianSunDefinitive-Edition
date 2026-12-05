---
title: World effects follow the game speed and stop while the game is paused
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Fire, smoke, embers, heat shimmer, dust, water flow, waterfall spray, wall and cliff collapses, foliage sway, rain, snow,
spores, the drifting atmosphere and the ion storm's aurora ran at real-time speed whatever the game speed setting was. They
now run on game time: faster at the fast speeds, slower at the slow ones, and they stand still while the game is paused or
held by a dialog. The interface, the lightning flash and the radio interference still run in real time.

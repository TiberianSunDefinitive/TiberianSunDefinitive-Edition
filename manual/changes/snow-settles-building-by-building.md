---
title: Snow comes over structures one after the other
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

When enough snow has fallen during a battle, the 3D structures no longer all turn white in the same instant. One follows the other over some seconds, and on each the snow comes in gradually. The thaw goes the same way. It changes only what is drawn.

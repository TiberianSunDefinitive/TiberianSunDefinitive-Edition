---
title: Show the rim of a cloaked unit on every ground
category: fix
release: 26.12.21
targets:
- type: system
  id: cloaking
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

The bright rim that marks your own cloaked units took its strength from the ground behind them, so it was plain on snow and nearly gone on grass and at night. It now has the same strength everywhere. A cloaked unit of an enemy that you cannot detect still shows nothing.

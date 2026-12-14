---
title: A structure destroyed while it is still building collapses instead of vanishing
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, a structure destroyed while its build-up was still playing (just placed, or an MCV just deployed)
often vanished at once instead of collapsing, or another structure's picture sank in its place, and the result changed
from one game to the next. Its collapse now keeps its own copy of the half-built picture, so it breaks up and sinks like
any other structure's. Only what is drawn changes.

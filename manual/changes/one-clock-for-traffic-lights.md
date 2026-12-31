---
title: Cars and people obey the traffic lights they stand at
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
---

The lights of a junction, the cars and the people on foot now go by one clock. Before, each had its own, so cars stopped at green or in the middle of a junction, and people walked across moving traffic.

- A car stops before the zebra when the light for its road is amber or red, and waits until it is green. It does not stop inside a junction.
- People step off the kerb only while the cars they walk across have red, and only when they can reach the other side in time.
- The lights keep their phase after a saved game is loaded.

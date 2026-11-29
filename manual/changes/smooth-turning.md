---
title: Smooth turning for vehicles
category: feature
release: 26.11.19
targets:
- type: key
  id: SmoothTurning
  effect: added
---

With the Modern HD look, vehicles, hovercraft and aircraft are drawn at their exact turn angle instead of the nearest of 128 prepared poses, so the hull and its shadow turn without steps even at slow turn rates. A moving vehicle also follows a smooth curve through its recent positions and points along it, so it sweeps through a corner instead of changing heading in jumps. The drawn position stays within about a tenth of a cell of where the vehicle is and its heading within 4 degrees of its real facing. Facing, turn rate, cell-to-cell movement, firing arcs and timings are unchanged, and walkers and vehicles drawn from sprites keep their painted frames. `[Video] SmoothTurning=` (default `yes`), also the row "Smooth turning" on the Video options page, turns it off. The Classic look and the classic view ignore it.

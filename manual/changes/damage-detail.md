---
title: Damage detail shows the damage stage of bridges, walls and other structures
category: feature
release: 26.11.13
targets:
- type: key
  id: DamageDetail
  effect: added
---

In the GPU world view's true-colour look, bridges, walls, fences, civilian and tech structures, trees and rocks now show their own damage. A bridge deck cracks, chips and darkens stage by stage and shows bare rebar and steel; the stage before a span collapses sags and flickers, and the broken ends of a destroyed span smoulder. A wall or fence takes cracks and scorch on top of its damage frames. Wooden, concrete, rock and steel pieces each get their own marks.

When a bridge, wall or head drops a stage, a puff of dust and a few chips fall from it. Blasts leave a scorch on the piece that fades over four seconds.

The Damage detail row on the video options page, kept in `[Video] DamageDetail=` (default `yes`), turns the whole set off. It changes only what is drawn: maps, saves and the simulation are untouched.

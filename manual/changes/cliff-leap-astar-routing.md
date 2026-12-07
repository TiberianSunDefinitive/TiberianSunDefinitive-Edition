---
title: Plan 4-cell cliff leaps directly inside A* routing
category: feature
release: 26.12.4
targets:
- type: key
  id: CliffLeap
  effect: changed
---

Units with `CliffLeap=` can now span up to 4 cells horizontally across cliffs and expand directed per-cell
cliff-leap edges directly inside the A* pathfinder without hierarchical subzone pruning hiding valid routes.
Target approach, firing-position reachability, group move placement, and shrouded move orders all honor each
unit's cliff-leap reachability (`down` vs `both`), and a leaper waiting for a blocked landing scatters only
idle friendly units so moving allies keep their orders. Saves are unchanged.

---
title: Plan wall runs with the stock wall cursor
category: feature
release: 0.2.22
targets:
- type: system
  id: production
  effect: changed
---

Under the Definitive rules a player carrying a wall (concrete, Nod wall, sandbags, Firestorm sections,
laser fence posts) keeps the stock cursor and the stock click. A drag lays a straight run along the
longer axis, Ctrl+drag a box outline, and Ctrl+click a ring round the base with a three-cell opening
nearest the click. The plan is drawn in the placement cursor's own green and red cells with one label,
for example `12 walls  $150`, and leaves the wall on the cursor; a right click puts the cursor away and
hands the wall back with its price. A plan lays one section every three game frames (a fence post
every stock purchase time, 108 frames at full power) and costs one wall price per line of up to five
sections, charged as the line's first section goes up. Each new overlay wall section, planned or
clicked, is drawn rising out of the ground in under a second with a small sideways shake, dust and a
quiet gate grind, then one slam; the wall is solid from its first frame. Walls, gates and fence posts do
not extend the build area: a wall, planned or clicked, must be within reach of the house's other
structures, so walls no longer creep outward section by section. The wall's cameo shows the plan as a
stock build: count, one clock sweep over the plan and `ON HOLD`; a right click holds it, a second
cancels it, a left click resumes it. Tab and Backspace are no longer used by walls.
Classic and CnCNet are unchanged, apart from the stock fill preview drawn as cursor cells.

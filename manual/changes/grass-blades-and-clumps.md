---
title: Grow grass blades and clumps on grass ground, flattened where units pass
category: feature
release: 26.12.15
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: key
  id: GrassBlades
  effect: added
---

Grass ground in the temperate theatre (the Green tiles and the grass parts of the grass and clear blend tiles) has two
new layers in the GPU world view, in the Modern HD look.

The ground under the grass is shaded in clumps fixed to the map, each about a quarter of a cell wide. A clump leans out
from its centre, with a slant of its own and the push of the wind, so its side toward the sun is lit and the gaps
between clumps are darker. Neighbouring clumps move a little out of step in a gust. Some clumps are drier and turn
yellow-olive, more of them next to Tiberium. At dawn and dusk the clumps leaning away from the sun have a warm rim.

Short blades, three to eight pixels tall, stand on the grass. Each blade leans with its clump and the wind and
flutters in gusts. A blade darkens the ground at its root and lightens it at its tip; it never paints a colour of its
own, so the light, night, fog and weather of the ground stay as they were. The blades have depth: a soldier or vehicle
standing in grass has its feet among the blades in front of it. Blades leave cells with Tiberium, walls, craters,
structures and trees alone, and fade out toward ground that is not grass.

Ground units the player can see flatten the blades they walk or drive over. A trail stays flat for four seconds and the
blades stand again over the next half minute. Units under shroud or fog, stealthed units and burrowed units leave no
trail.

The Grass blades row on the video options page, kept in `[Video] GrassBlades=` (default `yes`), turns the clumps, blades
and trails off. With Reduce flashes, the blades do not flutter. The snow theatre, the classic view and the Classic 1999 look are
unchanged. None of it touches the simulation, saves or multiplayer.

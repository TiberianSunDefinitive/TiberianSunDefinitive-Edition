---
title: Huge and Gigantic random maps
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
- type: format
  id: map-seed
  effect: changed
---

The random map generator has two more steps for width and height after
Extra large: Huge (230 cells) and Gigantic (350). Their side is the same for
every player count. The randomize button and the World Domination Tour keep
to the first four. A third step, Colossal (480), is written but not offered
yet, because a match on it is still too heavy; a seed file that asks for it
gets Gigantic.

On the new steps the Tiberium fields and their total, the settlements, the
tech structures and the veinholes grow with the area of the map, and the
starting points spread over all of it. Maps are also generated faster, most
of all the large ones.

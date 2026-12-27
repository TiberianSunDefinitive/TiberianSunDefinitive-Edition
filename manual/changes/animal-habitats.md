---
title: Bind creatures to the ground they live on
category: feature
release: 26.12.20
targets:
- type: system
  id: movement-and-terrain
  effect: changed
- type: key
  id: Habitat
  effect: added
- type: key
  id: HabitatRange
  effect: added
- type: key
  id: HabitatStorm
  effect: added
- type: key
  id: HideFrames
  effect: added
- type: key
  id: StartHideFrame
  effect: added
---

A vehicle or infantry type can set `Habitat=`, a list of the kinds of ground it may stand on: `Water`, `OpenWater` (no land or beach within 2 cells), `Shore` (beach, and water next to land), `Swamp`, `Falls` (wet ground within `HabitatRange=` cells, 5 by default, of a waterfall or a dam), `CliffEdge`, `Urban` (pavement, paved roads, tunnel mouths and ground within 3 cells of a civilian structure) and `Air` (the whole map). Any one that fits is enough. `HabitatStorm=yes` allows it only while an ion storm lasts.

Such a creature cannot be placed, wander, chase or be carried onto other ground. It takes no notice of prey it could not follow and cannot reach from where it stands, and it goes back to where it started when its prey leaves. In the Snow theater no type with `Habitat=` can exist. In the Pacific Northwest theater the pools of its own swamp set count as `Swamp`, its mountains as cliffs, and the mountain blocks with a waterfall or a spring as `Falls`. The ground is judged as the map had it at the start, so a town that is destroyed keeps its creatures and new pavement attracts none.

A creature drawn as a sprite plays its `StandingFrames=` as a loop, its attack frames from the first to the last, and can have a block of `HideFrames=` between the attack and the death frames.

Types without `Habitat=` are unchanged. The sorted map is kept in saves (save format 0x000267).

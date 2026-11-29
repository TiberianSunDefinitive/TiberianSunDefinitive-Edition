---
title: GPU world view
summary: "The way the game draws the world: lights and glows, ground marks, trees and plants, and the effects that change only the picture."
category: rendering-presentation
keys: []
related:
  - type: system
    id: ion-storms
  - type: system
    id: map-visibility
---

The GPU world view is the only way the game draws the world. Its effects change the picture and not the game state. Glows and flashes use the same height-aware shroud rule as the soft shroud, so a glow does not show from a shrouded cell and does not disappear from visible raised ground.

Lamps, fires, Firestorm walls and Tiberium fields light the ground and what stands on it in the spotlight style: an evenly lit pool with a soft rim that tints the colour underneath. A Tiberium field's light is one smooth pool that follows the field's outline loosely, with no cell edges at any zoom. The Firestorm wall's blue ground light casts no per-cell shadows, and each segment's light blends through a smooth window. The green parts of the Firestorm crystal ground stay lit at night and pulse slowly.

On snow-theatre maps infantry leave paired footprints and tracked and wheeled vehicles leave two parallel track bands. Walkers leave large footfalls, and hover units, aircraft, and units on roads, ice, rock or water leave nothing. Cloaking, cloaked and uncloaking vehicles and infantry leave none either. The marks fade about three times faster during snowfall.

The wind sway of trees and Tiberium plants follows each sprite's own drawn structure: the foot stays planted, the trunk head bends a little and the crown moves more. The slow writhe of vein cells no longer opens dark seams between neighbouring cells. Taillights follow the unit's locomotor, so legged and jumpjet units have none. The fire-effect size cache is cleared with the other effect caches when a scenario starts, so a move-order ripple is never drawn as a ground fire.

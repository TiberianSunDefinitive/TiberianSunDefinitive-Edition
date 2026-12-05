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

The playable area, the region [`LocalSize`](/keys/localsize/) names, is drawn at full brightness out to its edge. The map outside it is drawn too and lies under shroud: the shroud closes over a cell and a half beyond the sides and over `36` pixels below the bottom, and the view stops where it is complete. Above the top it starts `36` pixels up and closes over the next `36`, so tall objects on the first rows stay in view. Where the map has fewer cells outside the playable area than that, the shroud closes sooner. The shroud and its cloud fill the whole view when the map is smaller than the view.

Water mirrors what stands upright behind it, such as cliff faces, structures, walls, trees, vehicles and bridges, and shows units, infantry and aircraft as an upside-down copy at their feet; `[Video] Reflections=no` turns this off. Wet pavement, rain puddles and the ice of snow maps mirror the same things more faintly. In a downpour puddles gather in hollows of flat bare ground and along dirt roads as well as in craters, and drain again after the rain. The sky and the sparkles on water take the colours of the hour, with a glitter on the waves at dawn, at dusk and under the moon.

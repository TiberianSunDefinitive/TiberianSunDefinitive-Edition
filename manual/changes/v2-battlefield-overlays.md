---
title: Show the build area while placing, keep the shroud under the interface, and point at threats off the view
category: feature
release: 0.2.0
targets:
- type: system
  id: base-adjacency
  effect: changed
- type: system
  id: map-visibility
  effect: changed
- type: system
  id: base-attacked
  effect: changed
---

While a structure is being placed, the battlefield shows the build area: every cell the structure could cover and still be close enough to the player's own base buildings. A light grid follows the cell edges over ramps and cliffs, and is kept faint so the ground stays clearly visible through it. A cell in the area that is clear carries a faint green tint (about 12 percent) and a thin outline, strongest beside the base and easing toward the edge of the area. A cell in the area that is blocked (a cliff, water, something standing on it, Tiberium where that is not allowed) carries no tint, a fainter outline and a small thin amber cross, so the two are told apart by pattern as well as colour. The edge of the area is one clear line. Past it thin grid lines fade out over three cells. Nothing is drawn over the shroud. The footprint under the cursor is stronger than the area round it: a green cell where the structure fits, a red cell with a thin cross where it does not, and an outline round the whole footprint that is green when the structure can be placed and red when it cannot. The old cursor shape is still used in the map editor.

The area comes from a distance field, the distance in cells from each cell to the nearest of the player's base buildings, worked out when placement starts, when the type changes, when the player's buildings change, or when the view scrolls away from the cells it covers. What stands on the cells is looked at again every eight game frames. Only cells on the view are drawn. The rules for where a structure may go are unchanged.

The soft shroud is now drawn under the interface instead of over it. The order is the battlefield, then the weather and the shroud, then everything the player reads: the build area, health bars and selection brackets, order lines, waypoints, messages, tooltips and the readouts over the battlefield. Opening a dialog or a v2 screen over a running game no longer lets the shroud, clouds and weather lapse behind it: every pop-up now keeps them on the paused battlefield, as the in-game menu already did.

While the radar is active, a pulsing red and amber glow along the edge of the view points toward trouble outside it: the player's own units or structures being hurt by an enemy, the radar's own alerts, and enemy units the player can see near the player's buildings. The glow sits where the direction to the trouble leaves the view, is longer and stronger the nearer it is, pulses about once a second and fades out five seconds after the last event. Several directions can show at once. It is cut by sharp alternating scanlines. Nothing under the shroud or fog and nothing cloaked is given away: an attack is placed at the player's own unit that was hit, and an enemy contact is only one the radar would show. With the radar off, jammed or not yet built there is no glow.

All three only draw. They read the game and change nothing in the simulation, the saved game or what is sent over the network.

A friendly vehicle or aircraft below 95 percent of its strength now keeps showing its health bar without being selected, the same bar a wounded soldier shows, and loses it again at 95 percent. The bar is drawn in the interface layer, so weather and shaders do not tint it. A subterranean unit shows it only on the surface. No unit the shroud, the fog or a cloak hides from the player shows one. `DamagedHealthBars=no` in `[Options]` of `SUN.INI` turns it off for vehicles and aircraft.

`ClickScheme` in `[Options]` of `SUN.INI` chooses which mouse button gives orders. `0`, the default, is the classic scheme: the left button selects and orders, the right button cancels and deselects. `1` is the modern scheme: the left button only selects, and a left click on open ground drops the selection; the right button gives the selection the order the left button gives in the classic scheme, with the force-fire, force-move and other modifier keys unchanged. Dragging the right button still scrolls the map. While a structure is being placed or a repair, sell, power, waypoint, beacon or super weapon mode is up, both schemes behave alike: the left button confirms and the right button cancels. On the radar the modern scheme's left button moves the view and its right button orders.

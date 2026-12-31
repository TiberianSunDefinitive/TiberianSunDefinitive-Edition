---
title: Subterranean units leave a moving soil ridge and settling furrow underground
category: feature
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: key
  id: BurrowTrail
  effect: added
---

Subterranean vehicles travelling below ground now show a low moving ridge of broken, ground-tinted soil pointing in the direction they are heading, with a little dust and crumbs at the prow and a trailing furrow that settles over roughly three seconds. Larger diggers such as the Montauk cut a wider ridge and furrow than the Subterranean APC and Devil's Tongue. The ridge follows ramps and terrain height steps, sorts beneath surface units and buildings, emits only faint dust on unliftable surfaces (paved roads, pavement, bridges and water), and draws nothing over buildings. When selected, the unit's selection bracket and health bar sit on the ground at that spot instead of below it.

When an enemy digger underground is revealed to the viewer by their own or an ally's sensor, the digger's own silhouette outline is drawn on top of the ridge at its true place, size and heading in its owner's house colour with a thin dark outer contrast edge, pulsing calmly about once a second without fully fading out. The outline fades in over about a quarter of a second when detected and disappears immediately when sensor coverage or visibility ends; it also shows over pavement, roads and bridges where only dust appears, and stays hidden behind and beneath buildings. Owner, allies and enemies without a sensor see no outline.

Visibility rules are unchanged: only the owner, allies and players whose own or allied sensors cover the cell see the trail, and any furrow or outline disappears immediately where sensor coverage, alliance or vision is lost. The "Burrowing trail" toggle on the Interface options page, stored in `[Video] BurrowTrail=` (default `yes`), turns both the soil trail and the sensed-enemy outline off. Classic look is unchanged, and nothing touches the simulation, sound, radar, saves or multiplayer.

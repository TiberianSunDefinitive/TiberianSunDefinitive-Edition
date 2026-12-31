---
key: BurrowTrail
scope: client-settings
label: "Burrowing trail"
see_also: ["BurrowSpeed", "AllowBurrowing"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini`, in the GPU world view's true-colour Modern HD look. With `yes`, subterranean vehicles travelling underground show a low moving ridge of broken, lifted soil pointing in their direction of travel, a little dust and soil crumbs at the head, and a trailing furrow that settles back into the ground over about three seconds. The ridge and furrow match the local terrain and scale with the vehicle's width; on unliftable surfaces such as paved roads, pavement, bridges and water only faint dust is drawn, and nothing is drawn over buildings. Visibility follows the game's existing rules (owner, allies, and cells covered by the player's or an ally's sensors, never over fog or shroud). When an enemy digger is detected underground by a player's or ally's sensor, its own silhouette outline is also drawn on top of the ridge at its true place, size and heading in its owner's house colour with a thin dark outer edge, pulsing calmly about once a second; the outline fades in over about a quarter of a second on detection, disappears immediately when sensor coverage is lost, shows on pavement, roads and bridges as well, and stays hidden under buildings. Owner, allies and enemies without a sensor do not see the outline. With `no`, both the underground soil trail and the sensed-enemy outline are turned off. The options row "Burrowing trail" (Interface, Units) writes it back. It changes only what is drawn and does not affect the simulation, sound, radar, saves or multiplayer.

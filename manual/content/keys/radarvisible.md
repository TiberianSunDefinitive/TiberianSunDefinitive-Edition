---
key: RadarVisible
summary: Whether the object bypasses discovery and sight checks on the radar.
see_also: [Invisible, "system:cloaking"]
when_omitted:
  kind: value
  value: "no"
---

`RadarVisible=yes` puts an object on the [radar](/systems/cloaking/#on-the-radar) even before the player discovers it. Shroud, fog of war, cloaking, tunneling and the radar-invisible ability cannot hide it.

[`Invisible=yes`](/keys/invisible/) still hides the object from every house. A [Mobile Radar Jammer](/systems/cloaking/#mobile-radar-jammer) can still hide it from enemies. A BuildingType set to [`InvisibleInGame=yes`](/keys/invisibleingame/) has this key forced back to `no` afterwards.

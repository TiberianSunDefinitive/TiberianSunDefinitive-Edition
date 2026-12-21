---
key: Shadow
scope: animtype
label: "Paired animation shadow frames"
summary: "Enables paired shadow frames stored in the second half of an animation SHP."
see_also: ["Layer", "Flat", "Tiled"]
when_omitted:
  kind: value
  value: "no"
---

When enabled on an animation type whose SHP has at least two frames, the second half of the frame table supplies a darkened shadow frame for each corresponding body frame in the first half. Usable stage counts, loop ends, and `Biggest` stay bounded to `total / 2` so shadow frames do not become animation stages or middle events.

Shadow frames draw on normal and flat animation paths using `SHAPE_DARKEN` and `ZGRAD_90DEG`. Tiled, bouncing, single-frame, and flaming-guy animations skip paired shadows.

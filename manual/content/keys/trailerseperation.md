---
key: TrailerSeperation
summary: The number of frames between one trail animation and the next.
see_also: ["TrailerAnim"]
when_omitted:
  kind: value
  value: "0"
---

The animation sheds a [`TrailerAnim`](/keys/traileranim/#scope-animtype) on every frame of the game clock whose number is a multiple of this figure, so `1` leaves one every frame and `4` leaves one every fourth. A figure of `0` counts as `1`. The clock is the game's and not the animation's own, so two animations of the same type created a frame apart still drop their trails together.

The setting is consulted only where a trailer animation is named. A negative figure behaves as its magnitude, since the test asks only whether the frame divides evenly.

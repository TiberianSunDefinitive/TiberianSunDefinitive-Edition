---
key: RandomRate
summary: The pair of playback rates a new animation picks its frame delay from.
see_also: ["Rate", "Normalized", "RandomLoopDelay"]
when_omitted:
  kind: unchanged
  note: Each half is read separately and -1 is treated as absent, leaving that bound as it stands.
---

Both numbers are animation frames per minute of game time, and each is stored as `900` divided by it in whole numbers — the same conversion [`Rate=`](/keys/rate/#scope-animtype) uses. A wait is picked from the whole numbers between the two stored bounds when an animation of the type is created, and picked again when an animation chains into the type. While both bounds are zero the flat rate is used instead.

A rate of `0` or below stores no wait for that bound, and `-1` in either half leaves that bound at whatever it already held rather than storing anything.

The two numbers are stored as waits, so the higher rate gives the shorter wait. The order they are written in does not matter: `RandomRate=600,220` and `RandomRate=220,600` both pick a wait of between one and four frames.

A value carrying only one number is [malformed](/formats/ini-syntax/#malformed-values) and leaves both bounds as they stand.

[`Normalized=yes`](/keys/normalized/#scope-animtype) rescales whichever wait comes out of the pick.

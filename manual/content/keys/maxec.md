---
key: MaxEC
summary: The base lifetime of a particle, in frames.
see_also: ["MaxDC", "DeleteOnStateLimit", "NextParticle", "BehavesLike"]
when_omitted:
  kind: value
  value: "1"
---

A particle is created with this many frames to live plus a random extra, and is removed when the count reaches zero. For a [`Railgun`](/keys/behaveslike/#scope-particletype) particle the extra is a fixed 0 to 9 frames; for every other behavior it is a random amount smaller than this value itself, so a cloud created in one burst thins out over a spread of frames roughly as wide as the lifetime rather than vanishing all at once. Frames run fifteen to the second, so 900 is a game minute.

Expiring is also what triggers a [`NextParticle`](/keys/nextparticle/) successor, and a particle that is killed early by [`DeleteOnStateLimit`](/keys/deleteonstatelimit/), by striking the ground, or by slowing to a halt spawns its successor just the same.

A lifetime of `0` or `-1` counts as `1`.

:::caution[The countdown holds sixteen unsigned bits]
A lifetime of `-2` or less, or a lifetime and extra that together exceed 65,535, wraps rather than clamping. The usual result of such a negative figure is a particle that lives out almost the full 65,535 frames — over an hour of game time — instead of dying at once, and a system that waits for its last particle to die waits that long with it.
:::

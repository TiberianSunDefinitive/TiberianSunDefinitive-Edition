---
key: SingleBurstReport
summary: "Whether a burst weapon plays its firing report only on the first shot of each burst."
see_also: ["Burst", "Report", "BurstDelay0"]
when_omitted:
  kind: value
  value: "no"
---

When enabled on a weapon with [`Burst`](/keys/burst/) above `1`, [`Report`](/keys/report/#scope-weapontype) plays only on the first shot of each burst. Later shots in the same burst stay silent while keeping the same projectiles, timing, recoil and muzzle effects.

Weapons with `Burst=1` and tertiary-slot single shots play on every shot. Resuming an interrupted partial burst stays silent until that burst finishes or resets.

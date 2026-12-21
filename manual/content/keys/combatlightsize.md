---
key: CombatLightSize
summary: "Fraction of the maximum explosion flash radius used by a warhead flash."
see_also: ["Bright"]
when_omitted:
  kind: value
  value: "0"
---

Set in a warhead section of `RULES.INI`. Values above `0` clamp to `[0, 1]` and multiply by `63` (without applying the legacy minimum of `21`). Zero, negative or non-finite values keep the damage-based flash formula clamped to `[21, 63]`.

Only flash lighting size changes; damage, flash eligibility and explosion position are unaffected.

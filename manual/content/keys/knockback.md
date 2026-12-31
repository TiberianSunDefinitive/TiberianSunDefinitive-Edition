---
key: Knockback
summary: Sets radial blast knockback impulse strength against infantry.
see_also: [InfantryPhysics, InfantryRagdolls, "system:warheads"]
when_omitted:
  kind: value
  value: "-1"
  note: Auto-derived from warhead properties (rocker HE blasts, wide explosions, and crusher-roller bites).
---

Read on a `WarheadType` in `rules.ini` and clamped to `-1`–`300`. `-1` auto-derives knockback from the warhead's blast characteristics, `0` disables knockback and ragdoll throws, and positive values set the impulse strength directly.

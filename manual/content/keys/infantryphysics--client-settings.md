---
key: InfantryPhysics
scope: client-settings
label: Skirmish developer override
see_also: [Knockback, InfantryRagdolls, "system:developer-mode"]
when_omitted:
  kind: value
  value: "yes"
---

Read under `[Developer]` in `SUN.INI`. In skirmish matches when `[Developer] Enabled=yes`, setting `InfantryPhysics=no` disables deterministic infantry collision and knockback physics even if `[General] InfantryPhysics=yes` is set in rules.

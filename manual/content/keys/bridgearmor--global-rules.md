---
key: BridgeArmor
scope: global-rules
summary: "Armor type used to scale bridge damage when `[CombatDamage] UseBridgeHealth` is `yes`."
when_omitted:
  kind: value
  value: "none"
---

Consults the attacking warhead's `Verses=` modifier for this armor type before subtracting damage from each bridge cell's cumulative health counter. Ignored when `UseBridgeHealth` is `no` or for Ion Cannon strikes.

---
key: IceStrength
scope: global-rules
summary: Threshold rolled against explosion strength before cracking an ice cell.
see_also: [IceDestructionEnabled]
when_omitted:
  kind: value
  value: "0"
---

Set under `[CombatDamage]`. Zero or negative values let every eligible explosion crack ice without a random roll. Positive values require `Random_Pick(0, IceStrength) < strength` before calling `Crack_Ice`.

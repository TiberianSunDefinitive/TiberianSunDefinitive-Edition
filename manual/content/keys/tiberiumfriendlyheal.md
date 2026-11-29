---
key: TiberiumFriendlyHeal
summary: "The percentage of a hit's damage that heals objects Tiberium heals or cannot hurt, in place of damaging them."
when_omitted:
  kind: value
  value: "0"
---

Written as a percentage or a plain fraction, from 0 up. Above zero, any object that Tiberium heals or cannot hurt is healed by that share of the damage the hit would have dealt after armor and distance falloff, whoever owns it. Those objects are types with `TiberiumHeal=yes`, infantry with `TiberiumProof=yes`, and veterans with either ability.

---
key: VisceroidChance
summary: The percent chance that a soldier the warhead kills leaves a baby visceroid behind.
see_also: [InfDeath, TiberiumProof]
when_omitted:
  kind: value
  value: "0"
---

When a warhead with this key above zero kills an infantryman, the game rolls once with the synchronized random number generator. A roll below the percentage leaves a small visceroid on the victim's cell, owned by the neutral house, exactly as the death in Tiberium does. The soldier's own death, chosen by [`InfDeath`](/keys/infdeath/), still plays. The value is clamped to 0 through 100.

No roll is made, and nothing is left, when the soldier is Tiberium proof (`TiberiumProof=yes` or the veteran ability), when the soldier dies inside a building or transport, or when the scenario sets `TiberiumDeathToVisceroid=no`. A cell that holds a vehicle gets no visceroid even after a successful roll. Only the Definitive ruleset uses the key.

```ini title="YRPARITY.INI"
[Chemical] ; example WarheadType
VisceroidChance=25
```

The value is read from the rules on every load and is not stored in saves.

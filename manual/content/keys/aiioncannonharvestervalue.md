---
key: AIIonCannonHarvesterValue
summary: The ion cannon rating a computer house gives an enemy harvesting vehicle.
see_also: [IonCannonDamage, "system:superweapons"]
when_omitted:
  kind: value
  value: "0,0,0"
---

The rating covers a [`Harvester=yes`](/keys/harvester/) UnitType and is the first of the three vehicle tests, so a harvester is never rated as a deployer or a transport. Like every list in this family it is read at the firing house's own difficulty slot, with one entry each for easy, normal and hard. A list shorter than three entries repeats its last entry for the slots past its end, and one that no rules layer sets holds `0` for every difficulty. The rating is consulted only while [the target's strength is at or below `IonCannonDamage`](/systems/superweapons/#the-computers-use) — a harvester above that figure is left at 1.

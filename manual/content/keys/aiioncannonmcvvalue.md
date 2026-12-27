---
key: AIIonCannonMCVValue
summary: The ion cannon rating a computer house gives an enemy vehicle that deploys into a construction yard.
see_also: [IonCannonDamage, BuildConst, "system:superweapons"]
when_omitted:
  kind: value
  value: "0,0,0"
---

The test is on the vehicle type's [`DeploysInto`](/keys/deploysinto/) matching the first entry of [`BuildConst`](/keys/buildconst/) exactly, so a second construction-yard type listed there is not covered and a vehicle that deploys into anything else is not either. Like every list in this family it is read at the firing house's own difficulty slot, with one entry each for easy, normal and hard. A list shorter than three entries repeats its last entry for the slots past its end, and one that no rules layer sets holds `0` for every difficulty. The rating is consulted only while [the target's strength is at or below `IonCannonDamage`](/systems/superweapons/#the-computers-use) — a vehicle above that figure is left at 1.

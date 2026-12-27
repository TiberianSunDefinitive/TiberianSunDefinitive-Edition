---
key: AIIonCannonEngineerValue
summary: The ion cannon rating a computer house gives an enemy engineer.
see_also: [IonCannonDamage, "system:superweapons"]
when_omitted:
  kind: value
  value: "0,0,0"
---

The rating covers an [`Engineer=yes`](/keys/engineer/) InfantryType and is tested before the vehicle-thief rating, so a type that is both is rated here. Like every list in this family it is read at the firing house's own difficulty slot, with one entry each for easy, normal and hard. A list shorter than three entries repeats its last entry for the slots past its end, and one that no rules layer sets holds `0` for every difficulty. The rating is consulted only while [the target's strength is at or below `IonCannonDamage`](/systems/superweapons/#the-computers-use) — an engineer above that figure is left at 1, below every other candidate.

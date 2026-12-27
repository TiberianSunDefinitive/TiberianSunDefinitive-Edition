---
key: AIIonCannonAPCValue
summary: The ion cannon rating a computer house gives an enemy vehicle that can carry passengers.
see_also: [IonCannonDamage, "system:superweapons"]
when_omitted:
  kind: value
  value: "0,0,0"
---

The test is on the vehicle type's [`Passengers`](/keys/passengers/) being above zero, whether or not it is carrying any at the time, and is the last of the three vehicle tests; anything else is rated a flat 2. Like every list in this family it is read at the firing house's own difficulty slot, with one entry each for easy, normal and hard. A list shorter than three entries repeats its last entry for the slots past its end, and one that no rules layer sets holds `0` for every difficulty. The rating is consulted only while [the target's strength is at or below `IonCannonDamage`](/systems/superweapons/#the-computers-use) — a transport above that figure is left at 1.

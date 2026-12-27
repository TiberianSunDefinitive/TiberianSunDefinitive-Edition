---
key: WildGrowsInto
summary: "The vehicle type a creature turns into after an ion storm."
see_also: [WildGrowAge, WildGrowMax, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "none"
---

When an ion storm ends, a creature that was on the map when it began, and is at least [`WildGrowAge`](/keys/wildgrowage/) minutes old, is replaced by this type at full strength. The new type follows its own rules, so a type without a habitat may leave the water. Nothing grows while the owner already has [`WildGrowMax`](/keys/wildgrowmax/) of the new type.

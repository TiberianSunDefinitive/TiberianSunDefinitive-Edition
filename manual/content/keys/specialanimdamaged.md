---
key: SpecialAnimDamaged
summary: The animation the first special slot runs while the structure is damaged.
see_also: ["SpecialAnim", "ConditionYellow"]
when_omitted:
  kind: inherited
  note: The animation SpecialAnim names.
---

[The damaged form](/systems/building-animations/#the-damaged-form) covers when a slot picks this name over [`SpecialAnim`](/keys/specialanim/). A [`NukeSilo=yes`](/keys/nukesilo/) silo tests [`ConditionYellow`](/keys/conditionyellow/) as it [starts its launch animation](/keys/specialanim/#a-missile-silo), whereas a depot and a storage structure both ask for the healthy name when they fill the slot and reach this one only as the structure crosses the damage threshold with the animation already running.

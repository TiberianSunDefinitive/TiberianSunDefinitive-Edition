---
key: BaseUnit
summary: The UnitType handed to each house at a multiplayer start and counted as a base of its own.
see_also: ["system:crates", "system:starting-forces", BuildConst]
when_omitted:
  kind: value
  value: none
---

Nothing about the type itself marks it out; every effect follows from being named here. The value can list up to four types, separated by commas: each house is given the first whose [`Owner`](/keys/owner/) includes its country, and the first of the list when none does.

- With bases enabled, each house that is not passive is given one on its start position, or on the nearest cell the [placement search](/systems/starting-forces/#where-an-object-lands) finds within thirty-one cells, and it is the object a house's flag is attached to in capture-the-flag. Enabling bases also takes one off the lobby's unit count to pay for it.
- The random starting units are drawn from the [`AllowedToStartInMultiplayer=yes`](/keys/allowedtostartinmultiplayer/) types with this one held out, and the [average price](/systems/starting-forces/#the-budget) that decides how many are drawn leaves it out too.
- In a short game, a house holding no structures and no unit of this type is defeated.
- A crate collected by a house that has lost its base and can afford to rebuild [delivers one](/systems/crates/#money-and-free-units), and with bases disabled the random vehicle result refuses to hand out this type at all.
- The [Center Base](/commands/centerbase/) command looks for a structure of a type [`BuildConst`](/keys/buildconst/) lists, and falls back to a unit of this type when it finds no building of the player's at all.

:::caution[A match without this type starts without a base]
With no type named here, no base unit is placed at the start and no crate delivers one. A short game then counts structures alone, so a house that starts without any is defeated as soon as play begins.
:::

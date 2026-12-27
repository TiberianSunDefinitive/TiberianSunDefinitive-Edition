---
key: Invisible
summary: Whether the object is drawn for the player that owns it alone and kept off the radar entirely.
see_also: [InvisibleInGame, "system:cloaking"]
when_omitted:
  kind: value
  value: "no"
---

An `Invisible=yes` object is drawn normally for the machine whose own player owns it and not drawn at all on any other, whatever its cloak state. It is never plotted on the radar, and it is skipped by the tooltip, the cursor and click-selection on every machine but its owner's.

A BuildingType set to [`InvisibleInGame=yes`](/keys/invisibleingame/) has this key forced on afterwards, so that setting overrides an `Invisible=no` written in the same section.

No object shoots at one that is completely out of sight, unless its house senses the cell the target stands on. In a game against other machines an `Invisible=yes` object is out of sight for every house but its own, on every machine alike. In a campaign mission and a skirmish the local player's view decides for every house: the object is a target like any other while it belongs to the player, and out of sight while it belongs to anybody else.

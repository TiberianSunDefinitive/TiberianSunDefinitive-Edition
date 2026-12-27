---
key: Habitat
summary: "The kinds of ground a creature is bound to."
see_also: [HabitatRange, HabitatStorm, WildBehavior, SwampPatchSet, MountainSet, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "none"
---

A comma-separated list for a vehicle or infantry type. A cell that fits any one entry is enough:

| Entry | Ground |
| --- | --- |
| `Water` | Any water cell |
| `OpenWater` | Water with no land or beach within 2 cells |
| `Shore` | Beach, and water next to land |
| `Swamp` | Swamp tiles, and the pools of [`SwampPatchSet`](/keys/swamppatchset/) |
| `Falls` | Water, shore or swamp within [`HabitatRange`](/keys/habitatrange/) cells of a waterfall, a dam, or a [mountain block](/formats/theater-control/#mountain-blocks) of the kind `fall` or `spring` |
| `CliffEdge` | Level ground along the upper rim of a cliff or a mountain |
| `Urban` | Pavement, paved roads, tunnel mouths, and ground within 3 cells of a civilian structure |
| `Air` | Every cell of the map, bridge decks included |

A type with an entry here cannot be placed, wander, chase or be carried onto other ground, and cannot exist in the Snow theater at all. A name the list does not know is logged and skipped; when no known name is left, the type may stand nowhere.

An empty entry or `none` binds the type to nothing.

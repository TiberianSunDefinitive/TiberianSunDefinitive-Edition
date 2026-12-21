---
key: Torpedo
scope: bullettype
summary: Restricts a projectile to water targets and detonates it on land, bridges, or nearby enemies.
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, `Can_Fire` rejects targets whose cell is not `LAND_WATER`, and solo automatic target selection skips non-water targets while keeping the team target exception. In flight, the projectile detonates when entering non-water or a bridge cell, when passing within a third of a cell of a same-cell non-allied object, or when reaching its target or a non-allied object within two cells.

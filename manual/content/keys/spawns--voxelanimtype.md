---
key: Spawns
scope: voxelanimtype
label: Voxel meteor spawn type
see_also: ["SpawnCount", "IsMeteor", "IsTiberium"]
when_omitted:
  kind: value
  value: none
---

The voxel animation type a meteor's impact breaks into. The children are all created at once, at the point of impact, and with no owning house — so a child carrying [`IsTiberium=yes`](/keys/istiberium/#scope-voxelanimtype) is drawn in Tiberium colors where a piece thrown off a destroyed vehicle would not be. [`SpawnCount`](/keys/spawncount/#scope-voxelanimtype) fixes how many appear.

The branch belongs to [`IsMeteor=yes`](/keys/ismeteor/#scope-voxelanimtype) alone, and is skipped where the meteor comes down low over water.

A value naming no registered voxel animation is not refused: a type of that name is created on the spot, holding no artwork and every setting at its built-in value, and the impact spawns pieces of it.

:::caution[A type that leads back to itself spawns nothing]
A meteor naming its own type here, or any cycle of meteor types that leads back to it, breaks into no pieces. The impact still deforms the ground.
:::

---
key: SecondSpawnOffset
scope: aircrafttype
label: Alternating spawn launch offset
summary: Extra X,Y,Z lepton offset applied to odd-indexed spawned missiles when weapon Burst exceeds 1.
see_also: ["MissileSpawn", "Spawns", "SpawnsNumber"]
when_omitted:
  kind: value
  value: "0,0,0"
---

Read from the techno type's `ART.INI` section. When launching `MissileSpawn=yes` aircraft with a primary weapon whose `Burst` exceeds `1`, odd-indexed slots strictly below `Burst` add this offset to `Fire_Coord(0)`.

```ini title="art.ini"
[LAUNCHUNIT]
SecondSpawnOffset=16,-24,8
```

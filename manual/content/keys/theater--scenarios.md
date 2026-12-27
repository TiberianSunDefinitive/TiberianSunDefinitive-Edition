---
key: Theater
scope: scenarios
label: Scenario theater
see_also: [IceGrowthEnabled]
when_omitted:
  kind: value
  value: "TEMPERATE"
---

```ini title="map file"
[Map]
Theater=SNOW
```

The theater is settled before any of the map's contents are read, because it decides which tile, art and palette archives are mounted for the whole load. Three are registered, `TEMPERATE`, `SNOW` and `PACIFICNW` (Pacific Northwest), and the match ignores case. Beyond the artwork it also gates the snow-only behavior in the simulation, so [`IceGrowthEnabled`](/keys/icegrowthenabled/) does nothing outside the snow theater.

Unlike the rest of the scenario's settings, this one lives in the map's `[Map]` section.

A map that names any other theater does not load. The game reports that the map's data is damaged. A map with `PACIFICNW` is refused with a message, and left off the multiplayer map lists, where [a file of that theater](/formats/theater-control/) is missing.

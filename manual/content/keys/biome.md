---
key: Biome
summary: The kind of country a generated map is laid out in, as a position from 0 through 5.
see_also: [Time, Vegetation, WaterAmount, UrbanPresence, Theater]
when_omitted:
  kind: unchanged
  note: The read passes the current setting through, and the generator's settings outlive one map, so an omitted assignment keeps whatever the last map built in this session left behind.
---

The figure names the landscape and settles the theater the map is built in: `0` tundra and `1` taiga are built in the snow theater, `2` temperate, `3` desert and `4` mutated in the temperate one, and `5` Pacific Northwest in the theater of that name. [Map seed files](/formats/map-seed/) covers the section it is written in.

```ini title="map seed file"
[RandomMap]
Biome=2
```

Almost every later pass consults it. A snow theater map has its ambient light cut to three quarters of what the time of day would otherwise give. Tundra alone gets ice and arctic rivers and lakes; tundra and taiga share the arctic ground cover and the rural settlements, while temperate, desert and mutated get ordinary rivers and lakes, ordinary ground cover and full urban areas. The share of the map that water may claim is chosen per biome: Pacific Northwest claims the most of the six, and desert claims the least by a wide margin and grows no river at all. Mutated adds mold and crystal growths, and its buildings are the ones left standing in the worst condition.

Pacific Northwest is a rain forest coast. A wet enough map may lie by [the open sea](/systems/map-generation/#the-sea-and-dry-rivers-of-the-pacific-northwest), its lakes and coasts have beaches, one river in three is dry, and single swamp pools lie in the low ground. It has the most woods, which stand on rough ground, and green patches on the ground between them. Its ground is broken into smaller regions, which leaves more cliffs. Its settlements are rural ones along dirt roads, and with the Firestorm addon it holds a few patches of crystal ground.

The generator writes `[RandomMap] Biome=` into the built map, and the figure selects the map's weather environment in the GPU world view: `Biome=4` selects the Mutated one (`ENV_MUTATED`) and `Biome=5` the Pacific Northwest one (`ENV_PACIFICNW`).

The map generator dialog offers mutated only where the Firestorm addon is present and Pacific Northwest only where the files of [its theater](/formats/theater-control/) are, and a tournament territory brings a biome of its own. However the figure arrives, one outside `0` through `5` counts as the nearer end. Mutated is built as temperate where the addon is absent. A game that starts from a file with Pacific Northwest is refused with a message where the theater is not installed.

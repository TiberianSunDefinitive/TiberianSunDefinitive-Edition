---
key: UrbanPresence
summary: How built up a generated map is, as a figure from 0 to 100.
see_also: [Biome, Vegetation]
when_omitted:
  kind: unchanged
  note: The read passes the current setting through, and the generator's settings outlive one map, so an omitted assignment keeps whatever the last map built in this session left behind.
---

What the figure buys depends on the biome. Tundra, taiga and Pacific Northwest get rural settlements: a road junction on open ground with room around it, a handful of civilian buildings along the roads and a few civilian vehicles. Temperate, desert and mutated get urban areas as well, each a paved district grown out from a cell with its own road network, buildings and traffic. There the figure is the chance in a hundred that a settlement is an urban area. [Map seed files](/formats/map-seed/) covers the section it is written in.

```ini title="map seed file"
[RandomMap]
Biome=2
UrbanPresence=40
```

At `0` nothing is placed at all. On tundra and taiga the pass makes one attempt at a settlement for every three points, ten at `30`, and one more for every seven points after that, twenty at `100`; an attempt that finds nowhere suitable is spent all the same. On the other biomes the figure asks for one settlement from `2`, two from `35` and three from `68`, with ten attempts to place them, and it is also the chance in a hundred that a settlement is a paved district rather than a village on a dirt road; Pacific Northwest has only villages. On a [large map](/systems/map-generation/#huge-gigantic-and-colossal-maps) the settlements and the attempts grow with the area.

On a mirrored map every settlement stands once on each part, so the number is rounded to whole sets: at least one from `1` up, and two pairs from `68` on a map mirrored between two parts.

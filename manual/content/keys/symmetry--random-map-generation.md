---
key: Symmetry
scope: random-map-generation
label: Map symmetry mode
see_also: ["NumPlayers", "system:map-generation"]
when_omitted:
  kind: value
  value: "0"
---

Selects the geometric symmetry applied when generating a random map from `[RandomMap]`. Valid values are `0` (Off), `1` (180-degree rotation around the diamond center), and `2` (4-Way, combining 180-degree rotation with `X`/`Y` reflection). [Map seed files](/formats/map-seed/) covers the section it is written in.

```ini title="map seed file"
[RandomMap]
NumPlayers=2
Symmetry=1
```

In the skirmish generator UI and Map Seed dialog, 2- and 4-player maps default to `1` (180-degree symmetry) unless overridden, while other player counts default to `0` (Off). Loading an older seed file that omits `Symmetry` falls back to `0` so legacy seeds keep their original layout. Out-of-range values are clamped to `[0, 2]` through the dialog settings checks.

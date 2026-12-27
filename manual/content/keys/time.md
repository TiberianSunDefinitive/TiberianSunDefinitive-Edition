---
key: Time
summary: The hour a generated map is fought at, as a position from 0 through 3.
see_also: [Biome, UseTransitions]
when_omitted:
  kind: unchanged
  note: The read passes the current setting through, and the generator's settings outlive one map, so an omitted assignment keeps whatever the last map built in this session left behind.
---

The positions are `0` morning, `1` afternoon, `2` dusk and `3` night. [Map seed files](/formats/map-seed/) covers the section it is written in.

```ini title="map seed file"
[RandomMap]
Time=3
```

The hour settles the map's ambient light — three quarters at morning and at dusk, full at afternoon, half at night — which a snow theater then cuts to three quarters again, so the darkest map the generator builds is a snow map at night.

With [`UseTransitions`](/keys/usetransitions/) set the hour also names the settings file loaded into the map.

The figure is held to `0` through `3`, and one outside that range counts as the nearer end.

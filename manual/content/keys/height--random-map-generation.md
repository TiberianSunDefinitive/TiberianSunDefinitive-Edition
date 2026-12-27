---
key: Height
scope: random-map-generation
label: Generated map height
see_also: ["Width"]
when_omitted:
  kind: unchanged
  note: The read passes the current setting through, and the generator's settings outlive one map, so an omitted assignment keeps whatever the last map built in this session left behind.
---

The figure is a size index rather than a cell count. From `0` through `3` it is divided by three and used to interpolate the generated playable area's depth between a minimum and a maximum chosen by the player count, so `0` gives the smallest map for that many players and `3` the largest. At two players that range is 50 to 100 cells; it climbs with each further player, reaching 135 to 175 at eight. The indices `4` (Huge), `5` (Gigantic) and `6` (Colossal) stand for 230, 350 and 480 cells whatever the player count; Colossal is not offered yet. The generated map itself is twelve rows deeper than the playable area. [Map seed files](/formats/map-seed/) covers the section it is written in.

```ini title="map seed file"
[RandomMap]
NumPlayers=4
Height=3
```

The figure is held to the steps the build offers, in the dialog and when a seed file is read: a larger one becomes the largest step offered and a negative one becomes `0`. [Random map generation](/systems/map-generation/#huge-gigantic-and-colossal-maps) names the steps that are offered.

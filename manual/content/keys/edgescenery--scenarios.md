---
key: EdgeScenery
scope: scenarios
summary: Lets the view run past the playable area over the land of the map there.
see_also: [LocalSize, Size, "system:gpu-world-view", "system:map-generation"]
when_omitted:
  kind: value
  value: "no"
---

Set under `[Map]` in a map file, beside [`Size`](/keys/size/) and [`LocalSize`](/keys/localsize/). With `yes`, the GPU world view has no black border at the edge of the playable area. The view scrolls up to `240` pixels past it on the left and the right, `312` at the top and `96` at the bottom, at normal zoom, and the land there is drawn as it is in the map. It stops at least `60` pixels before the playfield ends, and a view larger than the map shows the land fade into mist over the next `72`. For the whole reach `Size` needs seven cells more than `LocalSize` on the left and on the right, sixteen above and eight below; a side with less shows less.

What players may do ends at the playable area all the same. Cells beyond it cannot be entered, built on, targeted or clicked, and the shroud and the fog there follow the nearest cell inside.

A side opens only where the playable area reaches the largest one the map has had or a trigger of it can still set. If a trigger makes the playable area smaller, its new edges are black, and they open when it grows back. If a trigger enlarges it past what `LocalSize` names, the sides move with it.

The random map generator writes the key for Pacific Northwest maps. Saves keep it. [`[Video] EdgeScenery=no`](/keys/edgescenery/#scope-client-settings) brings the black border back on one computer.

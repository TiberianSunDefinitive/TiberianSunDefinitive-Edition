---
key: ArchBridgeShare
summary: How many of a hundred elevated road bridges stand on arches.
see_also: [BridgeSet, NarrowBridgeSet]
when_omitted:
  kind: value
  value: "0"
  note: No bridge of the theater has arches.
---

An elevated road bridge has arches below its whole deck or none at all. Which bridges get them follows from the map cell a bridge begins at, so the same map always shows the same ones. `100` gives them to every elevated road bridge; railway bridges and the steel truss never have them.

The pictures are theater art: `ARCHRD` for the wide road bridge, `ARCHTW` for the two-lane bridge of [`NarrowBridgeSet`](/keys/narrowbridgeset/), each with the suffix of the theater. A theater that lacks a file draws no arches under that bridge. Of the supplied theaters only the Pacific Northwest has the files; its share is 65.

Up to eight cells of deck are one arch. A longer crossing falls into several of about equal length, with piers between them that stand in water or on a shore where they can, and not on a road.

Arches are drawn and nothing more. How a bridge is crossed, passed below, damaged, dropped and repaired does not depend on them.

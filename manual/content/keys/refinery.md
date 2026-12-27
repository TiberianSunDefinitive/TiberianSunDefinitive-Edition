---
key: Refinery
summary: Marks a building as a Tiberium refinery for its dock point and unloading animations.
see_also: ["system:tiberium", "DockUnload", "Storage"]
when_omitted:
  kind: value
  value: "no"
---

The flag moves the building's dock point half a cell east of its center, plays the production animation once a docked harvester has emptied itself, and keeps an idle harvester from parking on the building by sending it to a cell beside it.

Admitting a harvester in the first place is [`DockUnload=yes`](/keys/dockunload/), and storing what it brings is [`Storage`](/keys/storage/); neither follows from this flag.

The stock refinery (`PROC` with `Image=NAREFN`) uses its current owner's artwork. GDI uses the `GAREFN` building, concrete apron and side loader when all five shape files are available. Nod keeps the original refinery. Both use the same foundation, dock and unloading time.

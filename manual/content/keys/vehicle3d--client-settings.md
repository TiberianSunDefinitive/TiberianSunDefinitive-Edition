---
key: Vehicle3D
scope: client-settings
summary: Deprecated 3D vehicle toggle; vehicles and walkers with .TSM models always use the 3D renderer.
no_effect: true
see_also: ["HdArtwork", "Vehicle3DGait"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini` and ignored. Vehicles, aircraft and walking machines that have a 3D `.TSM` model in `HD\Vehicles\` are always drawn from it while uncloaked and undeployed. The model turns smoothly, sets walker feet down where they walk and casts a shadow of its own shape. The Wolverine's model (`SMECH.TSM`) also shows its own muzzle flames.

The crates, barrels, pipe bundles and planks of the maps (`CRAT01` to `CRAT04`, `CRAT0A` to `CRAT0C`, `DRUM01`, `DRUM02`, `PALET01` to `PALET04`) take a model of that name from the same folder, or `<name>_W.TSM` in winter. Its origin is the middle of the cell.

The 3D Harvesters use `HARV.TSM` in the field and `HORV.TSM` when unloading for GDI, and `NHARV.TSM` and `NHORV.TSM` respectively for Nod. If a Nod model is missing, the renderer tries the corresponding GDI model. The owner's side determines the model even when the player selects a different color.

GDI's Harvester carries a round tank on five axles. Nod keeps the original truck with a ribbed cargo box. Both lower a rake while stopped on a field. The conveyor carries green or blue crystals into the intake to match the Tiberium in the cell being harvested. When gathering ends, the belt stops and the rake lifts. None of this affects simulation state or multiplayer sync.

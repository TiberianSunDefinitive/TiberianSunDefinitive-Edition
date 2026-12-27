---
key: Vehicle3D
scope: client-settings
see_also: ["HdArtwork", "Vehicle3DGait"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini`. With `yes`, and with [`HdArtwork`](/keys/hdartwork/#scope-client-settings) on in the GPU world view's Modern HD look, a walking machine that has a 3D model in `HD\Vehicles\` is drawn from it. The model turns smoothly, sets its feet down where it walks and casts a shadow of its own shape. The files are `SMECH.TSM` for the Wolverine and `JUGGER.TSM` for the Juggernaut. The Wolverine's model also shows its own muzzle flames. With `no`, or without a file, the machine keeps its sprite, and so does one that is cloaked or being deployed.

The same setting controls the 3D Harvesters. GDI uses `HARV.TSM` in the field and `HORV.TSM` when unloading. Nod uses `NHARV.TSM` and `NHORV.TSM` respectively. If a Nod model is missing, the renderer tries the corresponding GDI model. The owner's side determines the model even when the player selects a different color.

GDI's Harvester carries a round tank on five axles. Nod keeps the original truck with a ribbed cargo box. Both lower a rake while stopped on a field. The conveyor carries green or blue crystals into the intake to match the Tiberium in the cell being harvested. When gathering ends, the belt stops and the rake lifts. The setting affects only the display. Players in the same match can use different settings.

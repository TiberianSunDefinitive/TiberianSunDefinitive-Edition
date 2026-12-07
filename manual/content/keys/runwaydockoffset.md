---
key: RunwayDockOffset
summary: Offsets an airstrip building's Docking_Coord() in leptons relative to its foundation center.
see_also: ["system:aircraft-operations"]
when_omitted:
  kind: value
  value: "0,0"
---

Specifies a `dx,dy` offset in leptons applied to `Center_Coord()` when computing `Docking_Coord()` on buildings with [`Airstrip=yes`](/keys/airstrip/).

This allows asymmetrical `Airstrip=yes` art such as a turnaround pad or side-mounted control tower alongside a multi-cell runway (for example `Foundation=4x3` with `RunwayDockOffset=-256,128`) to align aircraft parking, takeoff rolls, and landing rollout to the painted runway centerline rather than the overall building footprint center.

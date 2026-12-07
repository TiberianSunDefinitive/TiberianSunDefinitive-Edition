---
key: RunwayFacing
summary: Sets the takeoff and landing runway alignment direction for an Airstrip=yes building.
see_also: ["system:aircraft-operations"]
when_omitted:
  kind: value
  value: "S"
---

Specifies the compass direction (`N`, `NE`, `E`, `SE`, `S`, `SW`, `W`, `NW`, or numeric facing index `0..7` / raw 0..255 byte facing) along which [`HTOL=yes`](/keys/htol/) aircraft take off, roll on approach, and rest while parked on this [`Airstrip=yes`](/keys/airstrip/) structure.

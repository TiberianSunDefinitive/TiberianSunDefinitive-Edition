---
key: Foundation
scope: terraintype
label: Terrain footprint
when_omitted:
  kind: value
  value: "1x1"
---

The value is one of the same 23 size names [a structure uses](/keys/foundation/#scope-buildingtype), matched without regard to case, and anything else resolves to `1x1`. The terrain object stands on the same cells as a structure of that size, so `3x3Refinery` and `6x4` have the same irregular shapes. Only `0x0` differs: the object still stands on its own cell.

The cell the object is placed at is the top left one of its footprint. In every cell the object stops vehicles and fills the infantry standing places its [`TemperateOccupationBits`](/keys/temperateoccupationbits/) and [`SnowOccupationBits`](/keys/snowoccupationbits/) name, and all of them open up again when it goes.

```ini title="art.ini"
[MYBOAT] ; example fishing boat hauled out on a yard
Foundation=3x1
```

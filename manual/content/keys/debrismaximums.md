---
key: DebrisMaximums
summary: The largest number of pieces each debris type may contribute, one figure per entry.
see_also: [DebrisTypes, MaxDebris, MetallicDebris]
when_omitted:
  kind: value
  value: ""
---

```ini title="rules.ini"
[MYTANK] ; a UnitType registered in [VehicleTypes]
MaxDebris=6
DebrisTypes=MYSCRAP,MYTIRE ; VoxelAnimTypes registered in [VoxelAnims]
DebrisMaximums=4,2 ; at most four MYSCRAP, then at most two MYTIRE
```

The list is positional against [`DebrisTypes`](/keys/debristypes/): the first figure caps the first debris type, the second caps the second, and so on. Each figure is an upper bound on a random draw, not a fixed count — the entry contributes anywhere from zero pieces up to that many — and the draw is trimmed again by whatever remains of the [`MaxDebris`](/keys/maxdebris/) budget. A figure of `0` therefore never produces a piece from its debris type and hands the whole remaining budget to the next entry. A debris type with no figure in the list, or with one below zero, is treated the same way.

The list is read only while debris types are being walked, so it does nothing on a type that declares no [`DebrisTypes`](/keys/debristypes/).

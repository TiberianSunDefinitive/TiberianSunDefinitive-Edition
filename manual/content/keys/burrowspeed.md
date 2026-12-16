---
key: BurrowSpeed
summary: How fast a subterranean unit crosses underground.
see_also: [BurrowSpeedModifier, TunnelSpeed, Speed]
when_omitted:
  kind: context-dependent
  note: "A type that sets neither this key nor BurrowSpeedModifier crosses at 19 leptons a frame."
---

```ini title="rules.ini"
[MYDIGGER] ; a UnitType whose Locomotor tunnels
BurrowSpeed=12
```

The value is on the scale of [`Speed`](/keys/speed/) and sets only the crossing between going down and coming up; [`TunnelSpeed`](/keys/tunnelspeed/) sets those two. When [`BurrowSpeedModifier`](/keys/burrowspeedmodifier/) is set as well, the faster of the two counts. The crossing is never slower than one lepton a frame nor faster than one cell a frame.

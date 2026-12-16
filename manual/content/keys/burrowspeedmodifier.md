---
key: BurrowSpeedModifier
summary: How fast a subterranean unit crosses underground, as a multiple of its surface speed.
see_also: [BurrowSpeed, TunnelSpeed, Speed]
when_omitted:
  kind: context-dependent
  note: "A type that sets neither this key nor BurrowSpeed crosses at 19 leptons a frame."
---

```ini title="rules.ini"
[MYDIGGER] ; a UnitType whose Locomotor tunnels
Speed=6
BurrowSpeedModifier=1.5
```

The type's own [`Speed`](/keys/speed/) is multiplied by this value, without the changes veterancy or crates make to a single unit. When [`BurrowSpeed`](/keys/burrowspeed/) is set as well, the faster of the two counts, within the limits that page gives. Zero or less is the same as leaving the key out.

---
key: ImmuneToEMP
summary: Stops an EM pulse from stunning, powering off, downing or destroying objects of this type.
see_also: ["system:emp-pulse", "IsCoreDefender", "Cyborg"]
when_omitted:
  kind: context-dependent
  note: A BuildingType or UnitType uses its own `IsCoreDefender=` value. Every other type uses `no`.
---

```ini title="rules.ini"
[MYTANK]         ; a UnitType registered in [VehicleTypes]
ImmuneToEMP=yes
```

With `ImmuneToEMP=yes`, an [EM pulse](/systems/emp-pulse/) from any source does not affect objects of this type: a vehicle, landed aircraft, cyborg or burrowing object is not stunned, a landed aircraft is not wrecked, and a structure is not powered off or stunned. The key is three-valued. A structure or vehicle type that omits it is immune when it sets [`IsCoreDefender=yes`](/keys/iscoredefender/), which keeps the stock Core Defender immune, and `ImmuneToEMP=no` makes such a type vulnerable. Every other type that omits it is not immune.

The key matters only for objects a pulse can reach. Infantry other than [cyborgs](/keys/cyborg/), and aircraft one height level or more above the ground, are never affected.

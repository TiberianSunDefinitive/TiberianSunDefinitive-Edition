---
key: SoleSurvivor
scope: multiplayer-maps
label: Map Sole Survivor flag
see_also: [GameMode]
when_omitted:
  kind: value
  value: "no"
---

```ini title="MyArena.MPR"
[Basic]
SoleSurvivor=yes
```

Read from `[Basic]` and `[Multiplay]` in a loose multiplayer map (`.mpr` or `SS_*.MAP`). When either section sets `SoleSurvivor=yes`, the map is marked as a dedicated Sole Survivor arena (`SoleSurvivorOnly`), placing it in the Sole Survivor map list rather than standard skirmish and multiplayer lists.

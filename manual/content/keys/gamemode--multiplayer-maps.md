---
key: GameMode
scope: multiplayer-maps
label: Map game mode tag
see_also: [SoleSurvivor]
when_omitted:
  kind: value
  value: ""
---

```ini title="MyArena.MPR"
[Basic]
GameMode=SoleSurvivor
```

Read from `[Basic]` and `[Multiplay]` in a loose multiplayer map (`.mpr` or `SS_*.MAP`). If either section sets a value starting with `SoleSurvivor` (case-insensitive), the map is flagged as a dedicated Sole Survivor arena (`SoleSurvivorOnly`), placing it in the Sole Survivor map selection rather than standard multiplayer lists.

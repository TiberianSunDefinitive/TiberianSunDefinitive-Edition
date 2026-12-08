---
key: SoleSurvivor
scope: map-packets
label: Packet-listed Sole Survivor flag
see_also: [GameMode, WaypointFree]
when_omitted:
  kind: value
  value: "no"
---

```ini title="MyMaps.PKT"
[SS_ARENA] ; a section named by the packet's [MultiMaps] list
Description=Arena
SoleSurvivor=yes
```

Read from the map's section inside a scenario packet (`.pkt`). Setting `SoleSurvivor=yes` marks the map as a dedicated Sole Survivor arena (`SoleSurvivorOnly`), matching maps whose filename begins with `SS_` or whose `GameMode` starts with `SoleSurvivor`.

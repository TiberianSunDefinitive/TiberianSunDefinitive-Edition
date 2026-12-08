---
key: GameMode
scope: map-packets
label: Packet-listed game mode tag
see_also: [SoleSurvivor, WaypointFree]
when_omitted:
  kind: value
  value: ""
---

```ini title="MyMaps.PKT"
[SS_ARENA] ; a section named by the packet's [MultiMaps] list
Description=Arena
GameMode=SoleSurvivor
```

Read from the map's section inside a scenario packet (`.pkt`). When the value starts with `SoleSurvivor` (case-insensitive), the listing is flagged as a dedicated Sole Survivor arena (`SoleSurvivorOnly`), keeping it in the Sole Survivor map pool rather than standard skirmish and multiplayer lists.

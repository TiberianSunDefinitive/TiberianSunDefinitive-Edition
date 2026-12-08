---
key: WaypointFree
scope: map-packets
label: Packet-listed waypoint-free map flag
see_also: [SoleSurvivor, GameMode]
when_omitted:
  kind: value
  value: "no"
---

```ini title="MyMaps.PKT"
[SS_OPEN] ; a section named by the packet's [MultiMaps] list
Description=Open Arena
WaypointFree=yes
```

Read from the map's section inside a scenario packet (`.pkt`). When set to `yes` (or when the packet entry sets `MaxPlayers=0`), the listing is flagged as waypoint-free so game modes that generate spread starting positions dynamically (such as Sole Survivor) can host matches on the map even without authored start waypoints.

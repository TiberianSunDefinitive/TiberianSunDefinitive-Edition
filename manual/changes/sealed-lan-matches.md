---
title: Seal the datagrams of a match from a local network room
category: fix
release: 26.12.20
targets:
- type: system
  id: network-packet-validation
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
---

In a match started from a local network room each datagram carries a seal, and one without a valid seal is dropped. `GameID` in the launch file says which match the keys belong to. Launch files of other programs work as before.

A match through a tunnel takes datagrams only from the tunnel's own address and port.

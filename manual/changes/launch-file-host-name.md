---
title: Take the name of the host from the launch file
category: fix
release: 26.12.20
targets:
- type: format
  id: spawn-ini
  effect: changed
---

`HostName=` in `[Settings]` of a launch file holds the `Name` of the player who hosts the match, and only that player then counts as the host. The CnCNet and local network rooms write it. Without it the first player whose machine announces itself as the host counts, within the first 256 frames after the match began or was resumed.

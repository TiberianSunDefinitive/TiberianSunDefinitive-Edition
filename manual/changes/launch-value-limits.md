---
title: Hold room and launch file values to what the game offers
category: fix
release: 26.12.20
targets:
- type: format
  id: spawn-ini
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
---

A launch file's `UnitCount` is brought within 0 to 100 and its `TechLevel` within 1 to 10, and a room holds its options to the same limits. `Scenario` and `CustomLoadScreen` name files on this machine: a name that starts with a slash or holds a colon is not used. A chat message in a local network room is one line.

The launch files of one match must carry the same `AlliesAllowed`, `BuildOffAlly` and `AutoSurrender`. The machines compare them, and a match whose files differ ends before its first frame.

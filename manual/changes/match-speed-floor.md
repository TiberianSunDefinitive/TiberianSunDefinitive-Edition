---
title: Limit how far one slow machine lowers a network match
category: fix
release: 26.12.20
targets:
- type: key
  id: GameSpeed
  effect: changed
- type: system
  id: network-packet-validation
  effect: changed
---

A machine that needs long for each frame lowers the frame rate of a network match to 10 frames a second and no further. When it cannot keep up with that, the other machines wait for it in short steps, and truces, time limits and the shrinking zone last longer in real time.

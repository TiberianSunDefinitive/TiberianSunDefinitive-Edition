---
title: HD road tiles can follow neighboring pieces
category: feature
release: 26.12.20
targets:
- type: format
  id: theater-control
  effect: changed
---

HD terrain packs can supply a different picture where a road ends or meets another piece. Existing packs keep their usual pictures without a matching rule in `joins.txt`. The map and its movement rules stay the same.

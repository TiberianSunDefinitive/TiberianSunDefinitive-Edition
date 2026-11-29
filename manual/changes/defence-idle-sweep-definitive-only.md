---
title: Keep the idle defence turret sweep out of the Classic and CnCNet rules
category: fix
release: 0.2.1
targets:
- type: system
  id: target-selection
  effect: changed
---

The idle sweep of turreted defences (a defence with no target turns its turret 45 to 135
degrees every 5 to 8 seconds) ran under every ruleset and drew game random numbers. It now runs
only with `[General] DefenseIdleSweep=yes`, which the Definitive rules set; the code default is
`no`. Under the Classic and CnCNet rules a defence with no target holds its turret still, as in
the original game. A loaded save takes the key from the ruleset it was played on.

---
title: The harvester truce keeps a vehicle thief off a shielded harvester
category: fix
release: 26.11.2
targets:
- type: key
  id: HarvesterImmune
  effect: changed
credit: [ZivDero, AlexB]
---

A vehicle thief ordered onto an enemy harvester now selects it instead of showing the capture cursor when the harvester truce is set. The test compared the running vehicle against a list of types, so it could never match.

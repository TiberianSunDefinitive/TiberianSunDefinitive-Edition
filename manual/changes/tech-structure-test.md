---
title: Keep bridge repair huts and plain capturable buildings out of the tech structures
category: fix
release: 0.2.39
targets:
- type: system
  id: capture
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

A tech structure is a capturable building with a tech role (`TechBuilding=`, `Hospital=`, `Armory=`, `GrantsVeterancy=` or `ProduceCashAmount=`) that is not a `BridgeRepairHut=` building. The tech flag, the random map generator's tech pass and the computer's engineers use that one test. A bridge repair hut is never a tech structure whatever else its rules say, and an engineer still repairs its bridge. A building that is only capturable no longer flies a tech flag.

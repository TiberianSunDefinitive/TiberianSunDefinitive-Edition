---
title: Enable smooth car turning by default for wheeled recon and civilian vehicles
category: feature
release: 26.12.10
targets:
  - type: key
    id: WheeledCarTurn
    effect: removed
  - type: key
    id: Locomotor
    effect: changed
  - type: system
    id: movement-and-terrain
    effect: changed
  - type: system
    id: v2-shell
    effect: changed
---

Under the Definitive ruleset, the Attack Cycle (`BIKE`), Attack Buggy (`BGGY`), and civilian wheeled vehicles (`TRUCKA`, `TRUCKB`, `BUS`, `PICK`, `CAR`, and `WINI`) default to the `Wheeled` locomotor (`{4A58274B-9839-11D1-B709-00A024DDAFD1}`) with smooth car turning enabled across campaign, skirmish, and multiplayer unless overridden from `Drive` in a scenario file. Classic and CnCNet rulesets retain `Drive` turning.

The `[Developer] WheeledCarTurn` setting and the **Buggy smooth car turning** row on the Developer options page are removed.

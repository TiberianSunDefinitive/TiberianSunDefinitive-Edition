---
key: StopGuardsInPlace
summary: Makes the Stop command put a vehicle or soldier that is not a harvester on guard where it stands.
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules, the [`StopObject`](/commands/stopobject/) command puts every selected vehicle and infantry unit that is not a harvester or Vein harvester on guard where it stands, in addition to dropping its destination and target. `no` leaves a stopped unit on its order, as the original game does. A harvester is left out of this rule and keeps the original Stop rule instead: it is put on guard only while it is in its harvest mission, which includes driving home to a refinery, and otherwise keeps its order. A Vein harvester keeps its order.

The original rules always keep the stopped unit's order and ignore this key. Every machine in a network game reads the value from the same rules.

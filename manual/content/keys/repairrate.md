---
key: RepairRate
summary: The interval between structure repair steps and between self-healing steps.
see_also: ["system:repair"]
when_omitted:
  kind: value
  value: ".016"
---

The value is a fraction of a minute: the engine multiplies it by 900 frames and truncates, giving 14 frames at the default. Both paths test the global frame counter against that interval rather than counting from the moment each object started, so every [structure repair](/systems/repair/#the-repair-tick) and every [self-healing](/systems/repair/#self-healing) object in the match steps on the same frames.

The two paths cannot be timed apart. A service depot has [`URepairRate`](/keys/urepairrate/) and the infantry buildings have [`IRepairRate`](/keys/irepairrate/), but nothing separates a structure under the wrench from an object mending itself.

A value below `1/900` counts as one frame, so both paths then step on every frame.

---
key: PowerPlantToggle
scope: global-rules
label: "Power plants can be switched offline"
see_also: [TogglePower, "system:power"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[General]`. With it on, the power-mode cursor, the command bar's power button and the Toggle Power hotkey also switch a structure that supplies power offline and on again, if its type has [`TogglePower=yes`](/keys/togglepower/). An offline plant supplies nothing, and the power bar and the low-power effects follow at once. A plant can always be switched back on, also while its house is short of power or it is stunned by an EM pulse. A computer house never switches its own plants off and switches back on an offline plant it captures. Mission scripts that switch structures keep the original rule. With `no`, power plants are refused as before. It changes the simulation, so every player in a match needs the same rules.

---
title: Power plants can be switched offline
category: feature
release: 26.12.13
targets:
- type: command
  id: PowerObject
  effect: changed
- type: key
  id: PowerPlantToggle
  effect: added
---

Under the Definitive rules, the power-mode cursor, the command bar's power button and the Toggle Power hotkey also switch a structure that supplies power offline and on again: the Power Plant, the Nod Power Plant, the Advanced Power Plant and a captured dam. An offline plant supplies nothing, its turbines neither, and it shows the offline mark like every offline structure; the power bar and the low-power effects follow at once. A plant can always be switched back on, also while its house is short of power and while it is stunned by an EM pulse, and a house may switch off its last plant. A computer house never switches its own plants off, and one that captures an offline plant switches it back on. Mission scripts that switch structures off or on keep the original rule. A structure with `TogglePower=no` still cannot be switched; the Definitive `rules.ini` sets `TogglePower=yes` on the three power plants, which the original marked `TogglePower=no`. `PowerPlantToggle=no` in `[General]` refuses power plants as before. This changes the simulation under the Definitive rules.

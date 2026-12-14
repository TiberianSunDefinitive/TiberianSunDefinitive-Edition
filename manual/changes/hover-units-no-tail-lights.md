---
title: Hover units carry no tail lights
category: fix
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

At night the Hover MLRS (and any other unit on the Hover locomotor, such as the limpet drone) showed the red tail lights
of a wheeled or tracked hull. Tail lights now leave out every unit on the Hover locomotor, as they already left out
walkers, jumpjets, sprite units and NonVehicle units (`UnitLamps::Has_Taillights` in `code/unitlamps.h`). Head lamps and
every other unit are unchanged.

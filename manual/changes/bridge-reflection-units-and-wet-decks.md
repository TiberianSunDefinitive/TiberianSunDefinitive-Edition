---
title: Units on a bridge no longer cut a dark hole in its reflection, and bridges get wet like roads
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view a unit standing on a high bridge, or an aircraft or jumpjet passing in front of one, left a dark patch in the shape of the unit in the bridge's reflection on the water below, because the mirror lost the deck wherever the unit covered it. The reflection now shows the bridge's underside and side face whole, whatever stands on the deck; units still cast their shadows on the deck only. A low bridge's deck over open water no longer acts as water in dry weather, so units on it no longer show an upside-down copy on the deck. In the rain, bridge decks and bridge heads now count as wet road, like the roads beside them: lamps leave the same sheen on them, and a bridge head or a low deck mirrors what stands on it as the road does. A high deck shows no mirror image of the units on it. It changes only what is drawn.

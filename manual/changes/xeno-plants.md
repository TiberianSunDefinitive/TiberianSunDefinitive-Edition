---
title: Add plants that move and grow at Tiberium on random maps
category: feature
release: 26.12.20
targets:
- type: key
  id: LivingRound
  effect: added
- type: system
  id: map-generation
  effect: changed
---

A terrain object with `LivingRound` goes through its frames in an endless, smooth round, each one out of step with its neighbors. Random maps with Tiberium plant what the `[XenoFlora]` section of the rules lists: two or three species a map, in colonies of a big plant with smaller ones round it. Others grow only along the shores of water, and one kind stands in the heart of every field of blue Tiberium, where it can seed the field like a blossom tree. At night such a plant glows through the light of its field. A Megawealth match clears it with the Tiberium and gives the field its Tiberium Spike as before. None grow on snow maps. With 4 GB of video memory free the full detail of a zoomed view holds twice as much artwork (about 400 MB), so that colonies stay sharp on large screens.

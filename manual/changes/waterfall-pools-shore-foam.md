---
title: Waterfall pools no longer mirror the falls, and shore foam follows the painted bank
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the pool below a waterfall showed a bright, mirrored copy of the falls with straight, cell-shaped edges. Churned water mirrors nothing clearly, so the reflection now fades out softly where a fall churns the water, and calm water further out still mirrors the falls. Many waterfalls on the standard maps, those whose lower half stands at the height of the pool, were not recognised as falls at all, so their pools had no churn, spray or current; they now have them. The image of a cliff or a fall in the water now fades out over its last rows instead of ending on the straight line of the cliff top. On ordinary maps the lapping shore foam now runs along the bank the shore pieces paint, as it already did on snow maps, instead of along a smooth line that ignored it. The foam is as strong as before, and it takes the tint of the hour as the art round it does, so the churned water below a fall no longer turns brown at night. It changes only what is drawn.

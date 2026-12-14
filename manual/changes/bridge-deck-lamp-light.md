---
title: Lamp light carries onto bridge decks instead of stopping at the span
category: fix
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, the pool of a light post or a street lamp at a bridge head stopped in a straight line where the bridge span started, so the deck stayed dark next to a lit road. Bridge decks, high and low, are now lit as the road they carry: a pool runs across the head onto the deck and fades at its own edge. A lamp on the ground or the shore well below a high span no longer lights the deck, including the deck's near side face. Units on a deck and the reflections of a deck are unchanged. It changes only what is drawn.

---
title: Random maps no longer have holes in their cliffs
category: fix
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Random maps could show bare black places in the ground: a cliff corner without its piece (one corner in twenty on mutated maps), a whole cliff face missing where the two halves of a symmetric map met eight levels apart, high ground that ended right at a shore, a slit beside the head of a narrow elevated bridge, and half a wall in the inner corners of half-height plateaus. The causes in the bridge and half plateau passes are mended there; the rest is found and mended by a last pass over the finished map, before anything is shown. A slit beside the head of a narrow elevated bridge stays where closing it would wall the bridge in. When more than that stays bare, the map is laid out again from a seed derived from its own, the same on every machine; that gives another map for the same seed. No terrain with a start cut off from the others is taken in place of one with a slit.

A map without such places is the same map as before for the same seed. One with them differs only near them, unless it had to be laid out again. Cached previews of generated maps are rebuilt once.

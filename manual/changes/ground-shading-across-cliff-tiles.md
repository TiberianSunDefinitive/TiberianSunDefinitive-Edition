---
title: Carry ground shading across cliffs, rock slopes and cliff faces
category: fix
release: 26.12.1
targets:
- type: key
  id: GroundVariation
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the ground's slow tint, the soil colour near water and Tiberium and the drift of brightness, saturation and hue from Ground variation stopped at the edge of every tile that has no ground class: cliff pieces, rock slopes and rubble, shore pieces and the upright images that stand on tiles (cliff faces, ridges). Those tiles kept the unshaded art, so single cells along a cliff top or foot stood lighter or darker than the ground beside them, and a darker band meant for road edges ran along every cliff.

These tiles now take the same tint, soil colour and drift as the ground beside them. The drift is worked out once per cell and read between cell centres by every tile that is not water, so it has no step at any cell border; toward pavement and roads it fades over the cells on both sides of the border. Its pattern on a given map differs from earlier releases; its strength per kind of ground is unchanged. A shore tile's water is left out. The band of wear stays beside roads and pavement only. The darkening at a cliff's foot now includes the flat part of the cliff tile itself.

A cliff face or other upright image is lit as the ground it stands on at the point straight below each pixel, blended between cells like the ground, so its light no longer changes from cell to cell along a cliff under a lamp or on a map with height shading. Its brightness level is still that of the ground at its foot. Maps, saves and the simulation are untouched.

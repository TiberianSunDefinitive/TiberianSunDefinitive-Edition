---
title: Ground on slopes fades in and joins the flat ground
category: fix
release: 26.12.3
targets:
- type: key
  id: BlendGround
  effect: changed
---

Ground laid on stock slopes mostly no longer ends in hard-edged triangles (a few straight-edged triangles and seams still show along the edges of some grass patches). Where a slope takes only part of the ground round it, the ground fades out over several pixels along an irregular, noise-shaped edge instead of a straight 0/1 cut, and the slope masks drawn for the example case are softened the same way. Each slope cell takes one of four pictures, chosen by its map position (another variation of the plain tile and another edge), so neighbouring slopes no longer repeat one diamond. A slope laid with grass, sand or rough ground draws as that ground's blend class, so laid grass has the same grass look as the flat grass patches beside it instead of a darker, flatter green.

A slope now meets the flat patch it belongs to. A stock transition piece at the foot or top of a laid slope used to keep its clear-ground rim toward the slope, so a brown band ran between the slope's grass and the flat grass. That rim now takes the ground with the same soft edge. A slope beside the edge of a patch, or beside a slope laid with the same ground, counts that side as the ground, and a laid slope counts as its ground in the blend round it. Clear ground beside a slope now counts against the ground: a slope with one grass neighbour among three clear ones keeps its art, so a lone grass cell no longer lays grass across the slopes next to it.

Only the picture changes: the map keeps its tiles. The classic view, and Blend ground tiles off, draw as before.

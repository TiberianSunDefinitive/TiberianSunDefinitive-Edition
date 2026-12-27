---
key: Radius
scope: particletype
label: "Smoke successor radius"
summary: How far a smoke system throws the two successors of an expiring particle.
see_also: ["NextParticle", "NextParticleOffset"]
when_omitted:
  kind: value
  value: "0"
---

A smoke system replaces each expiring particle with a pair of [`NextParticle`](/keys/nextparticle/) successors thrown out on opposite sides of it, which is what makes a plume widen as it rises instead of staying a column. This figure sets how far: the X and Y displacements are each drawn between an eighth and a quarter of it, in leptons, and one successor takes the displacement while the other takes its mirror image. A figure from `0` to `7` displaces them by one lepton on each axis. The two are always placed symmetrically, so the pair straddles the point the original died at.

Nothing else reads the figure. Gas, weak gas and web systems place their single successor with [`NextParticleOffset`](/keys/nextparticleoffset/) instead, fire, spark and railgun systems create no successors, and no part of a particle's own drawing, collision or damage consults it.

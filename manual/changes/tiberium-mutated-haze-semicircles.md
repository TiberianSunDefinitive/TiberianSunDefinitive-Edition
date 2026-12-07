---
title: Fix dark half-circles over Tiberium fields on Mutated maps
category: fix
release: 26.12.4
targets: []
---

On maps with Mutated lighting, the subtle heat shimmer over Tiberium cells rendered with un-mutated daylight tint and a flat depth cutoff, splitting every cell's glow into a crisp dark half-circle with notched cutouts around tall units. Heat shimmer now samples the active Mutated light field and slopes its ground depth cleanly across each quad, leaving Tiberium fields as smooth, continuous pools of light.

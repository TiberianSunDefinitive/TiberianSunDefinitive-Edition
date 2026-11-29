---
title: Lift the 252 colour table limit of the GPU sprite pass
category: fix
release: 26.11.12
targets: []
---

The GPU sprite pass now holds 1008 colour tables at once instead of 252, so wide views over many
tinted cells (a 4K view of Dogma Day Afternoon) draw every sprite in its exact tint instead of the
nearest one. If a frame ever needs more, the extra sprites still draw, from the nearest table of
their own art, then of their house colour, then any table in use, and the game log counts them.
Frames that fitted before look the same pixel for pixel.

---
title: Draw lit iso tiles with an SSE2 span kernel
category: performance
release: 0.2.0
targets: []
---

The default depth-tested iso tile span writes eight pixels at a time when the
Z and alpha cursors sit on a contiguous run. Depth tests, 565 color, and alpha
lighting stay the same as the scalar loop. Runs that wrap the ring still wrap
one row at a time, then use the same kernel on the linear remainder.

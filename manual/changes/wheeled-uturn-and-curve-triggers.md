---
title: Wheeled vehicles avoid trigger cells on U-turns and fire curve cell triggers
category: fix
release: 26.12.21
targets: []
---

Wheeled vehicles in car mode no longer swing forward U-turns onto side cells that carry a tag or horizontal/vertical trigger-crossing line. When a curved segment crosses an intermediate cell that is neither its origin nor its head-to cell, it now runs the cell-trigger and active laser-fence checks for that cell once without invoking full end-of-cell side effects mid-curve.

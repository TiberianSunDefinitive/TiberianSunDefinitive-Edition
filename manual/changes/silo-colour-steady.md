---
title: Keep the silo Tiberium colour steady while it fills
category: fix
release: 26.11.12
targets: []
---

A silo's stored Tiberium no longer flickers between green and blue as the amount or the mix changes. The colour holds against small changes of the mix, then fades over about a fifth of a second, and the fill stage is held a little past its rounding edge so it does not flip back and forth. Only the drawing changes; what the silo stores is untouched.

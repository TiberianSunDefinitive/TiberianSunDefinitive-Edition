---
title: Use the same math library code on every processor
category: fix
release: 26.11.5
targets: []
---

The 64-bit game now turns off the C runtime's FMA3 code for its math functions. On a processor with FMA3 the runtime computed `sin`, `cos` and `pow` differently from one without it, in the last bit, and the simulation uses those functions, so two players on different processors could drift apart in a network match. A test over the engine's value ranges found hundreds of differing results in each of the three. Every machine now takes the same path. A saved game or recording made by an earlier build may therefore play out slightly differently, which a new release already causes.

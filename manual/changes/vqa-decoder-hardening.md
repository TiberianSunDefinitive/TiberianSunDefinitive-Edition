---
title: Damaged VQA movies no longer corrupt memory
category: fix
release: 26.11.17
targets: []
---

A movie chunk larger than its buffer, a compressed codebook, palette or pointer block that runs past its data, and a pointer stream that names a codebook entry that does not exist are now refused instead of read or written out of bounds. A frame whose pointer data is damaged is skipped and the picture stays as it was; the first one in a movie is logged. Codebook, pointer and palette buffers start zeroed. Shipped movies play as before.

The player can also hand each colour mode 4 frame to a GPU path that rebuilds it from the codebook and the pointer commands. Nothing draws with it yet. `[Debug] MovieParity=yes` in `SUN.INI` draws every frame on the GPU unseen and logs `[MOVIE_PARITY]` lines comparing it with the CPU picture.

---
title: The target laser line draws again in the GPU world view
category: fix
release: 26.12.1
targets: []
---

A Titan's or Mammoth Tank's target laser showed only its two end squares, a red dot at the gun and one on the target, in the GPU world view: every dash of its one-pixel dotted line was handed to the overlay with no length and dropped. Each dash now keeps half a pixel of length, so the dotted line between the squares shows as in the original game.

---
title: Universal GPU VQA movie restoration and display shape options
category: feature
release: 26.12.20
targets:
- type: key
  id: MovieFilter
  effect: added
- type: key
  id: MovieShape
  effect: added
---

Full-screen VQA cutscenes now decode, filter, and scale directly on the GPU through `bgfx` across
Direct3D 11, Direct3D 12, and Vulkan, replacing the per-frame 4K software bilinear scale and full-frame
surface upload. Captions and multiplayer skip-vote boxes composite as native-resolution premultiplied
overlays on top of the movie without filtering or color-key fringing.

The Display options page replaces **Stretch movies** with two rows (legacy `[Video] StretchMovies`
is still read when `MovieShape` is absent):

- **Movie filter** (`[Video] MovieFilter`, default `Restore`): `Sharp` (sharp bilinear), `Smooth`
  (anti-ringed 4x4 Catmull-Rom), `Restore` (persistent-block-ID VQA seam deblocking, contrast-cored
  FidelityFX CAS sharpening at native movie resolution, and anti-ringed Catmull-Rom),
  `Restore + de-dither` (`RestoreDeDither`, adding 15-bit RGB555 Bayer/checkerboard de-dithering
  ahead of seam deblocking), `AI (ClearReality)` (`AiClearReality`), and `AI (ClearReality Soft)`
  (`AiClearRealitySoft`), which run live 4x SPAN neural super-resolution in pure `bgfx` compute
  shaders (embedded Apache-2.0 FP16 weights, zero external DLLs, cached per decoded VQA frame).
- **Movie shape** (`[Video] MovieShape`, default `Original`): `Original (16:10)` (square pixels,
  1728x1080 at 1080p / 3456x2160 at 4K for 640x400 movies), `4:3` (CRT aspect ratio for classic
  640x400 / 320x200 movies while keeping widescreen MP4 replacements at their authored aspect), or
  `Fill` (stretch to fill the screen).

---
title: Zstandard asset compression, half-resolution auxiliary maps, and OGG Vorbis music streaming
category: feature
release: 26.12.21
targets:
- type: system
  id: rendering
  effect: changed
---

Added lossless Zstandard (`zstd 1.5.7`) decompression and `stb_vorbis` OGG Vorbis music streaming to shrink the full installation by over 70% (`61.82 GiB` to `18.11 GiB` full; `53.83 GiB` to `15.20 GiB` public) without changing gameplay or simulation behavior:

- **3D meshes (`TSM3`):** Added version 3 `.TSM` loading with independent compressed geometry prefixes, cross-variant `refPrefix` delta payloads (depth <= 2, FNV-1a 64-bit verification, 96 MiB LRU cache), `FLAG_NO_TEX` for texture-sharing Tiberium crystals, and `FLAG_HALF_AUX` for half-resolution auxiliary maps alongside full-resolution BC7 albedo.
- **HD terrain & ground sheets (`HDP v4` / `.HDG`):** Added `HDP_VERSION_ZSTD` (`4`) with `PNG-Sub` + Zstandard mip-0 storage and alpha-weighted mip generation for color tiles (preserving 3-mip streams for ground maps and bent-flow motion slots `>= 256`), transparent Zstandard loading for `.HDG` ground packs and animated cameo `_ANIM.DDS` files, and shared `HD\Terrain\glow_things*.hdp` lookup ahead of per-theatre packs.
- **True-colour sprites (`TC32`):** Enabled per-frame Zstandard compression (`COMP_ZSTD = 1`) with disjoint-span and aggregate decoded-size checks.
- **Audio & music:** Wired `stb_vorbis` into `miniaudio` for push-mode `.OGG` Vorbis music streaming (`Theme::Scan` resolves `.OGG`/`.FLAC` ahead of `.WAV`/`.AUD`) and IMA-ADPCM decoding across `vox`, `taunt`, `speechenvelope`, and `audiosample`, plus streaming slot-cleanup and ring-buffer wraparound hardening in `DSAudio`.

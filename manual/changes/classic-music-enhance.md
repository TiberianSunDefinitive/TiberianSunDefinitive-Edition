---
title: Real-time enhancement for classic mono and low-rate music
category: feature
release: 26.12.20
targets:
- type: key
  id: ClassicMusicEnhance
  effect: added
- type: system
  id: audio-options
  effect: changed
---

Added `[Audio] ClassicMusicEnhance=` (`0` Off, `1` Subtle, `2` Rich; default `1`) to enhance classic mono and low-sample-rate (`<= 24 kHz`) music tracks with gentle low-shelf warmth, ADPCM de-grit filtering, and subtle stereo space while keeping modern stereo music untouched.

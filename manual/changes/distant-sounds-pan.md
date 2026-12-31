---
title: Sounds to the side keep their loudness
category: fix
release: 26.12.21
targets:
- type: system
  id: audio-options
  effect: changed
---

A sound from the left or right of the view grows quieter on the far side only, by the amount the game asks for. The far channel used to fall off in even steps instead of decibels, which made sounds near the edge of the view too quiet.

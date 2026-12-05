---
title: Raise the night light limits
category: fix
release: 26.12.0
targets: []
---

A long active Firestorm wall round a lit base showed square blocks of missing light, sections past the 96th had no glow, and a silo's Tiberium light vanished when the view was zoomed far out. The GPU light pass now takes 256 lights a 64 pixel tile (was 64), 8192 lights a frame (was 2048), 1024 spill lights and 1024 glows a frame (were 96 each), and a silo's light no longer counts against the spill lights. The debug log line `[GPULIGHT_LOSS]` counts anything the limits still drop.

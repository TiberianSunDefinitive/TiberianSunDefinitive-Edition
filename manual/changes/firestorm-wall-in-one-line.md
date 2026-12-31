---
title: Firestorm Wall sections join in one line
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A line of Firestorm Wall was a row of emitter discs with braces between them. The 3D wall now has the sixteen joints of the original: an even grating between two rails on straight runs, and the disc only at ends, corners and junctions. The sections also stand in the middle of their cells, where they lay six pixels too high, so the wall no longer moves when it is switched on, and the seam between two sections is closed.

---
title: Faction alert sound when an enemy runs a radar scan
category: fix
release: 26.12.4
targets: []
---

Enemy `SUPER_RADAR_SCAN` activations now play a non-positional faction radar-alert sound for the local player (`Ambient\mradar5.wav` for Nod, `Ambient\mradar1.wav` for GDI and other factions) on the sound-effects mixer bus, falling back to stock radar audio when unavailable.

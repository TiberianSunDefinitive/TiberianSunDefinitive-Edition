---
title: Add a frame profiler and thread-safety checks for performance work
category: internal
release: 26.11.12
targets: []
---

A benchmark launch can now write a per-frame timing file (`Debug\FRAMEPROF.TXT` next to the executable) that splits a frame into simulation, render preparation (shroud, cell scans, light lists, glow, sprite recording, radar, HUD), uploads and the present, and times each phase of a mission load. Nothing is timed unless a benchmark launch asks for it, and nothing in the simulation reads the timers, so replays and checksums are unchanged.

Debug builds now stop if the simulation tick, the command queue or either random number generator runs off the main thread. The source lint test also counts thread, atomic and thread-local uses per file, so a new one in simulation code fails the test until a reviewer accepts it.

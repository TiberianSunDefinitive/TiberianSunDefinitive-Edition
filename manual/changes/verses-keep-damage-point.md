---
title: Read Verses percentages without losing a damage point
category: fix
release: 26.11.1
targets: []
---

A `Verses=` percentage such as `35%` was read through a single-precision number and came out a hair under 0.35, so some hits lost a point of damage. The percentage is now read exactly. This changes the simulation under the Definitive rules.

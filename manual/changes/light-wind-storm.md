---
title: Add a light wind storm to the weather look
category: feature
release: 0.2.0
targets:
- type: system
  id: ion-storms
  effect: changed
---

In the GPU world view a light wind storm now blows now and then for two and a half to five minutes. Gusts come and go inside it: dust (blown snow in the snow theatre) streaks and drifts across the ground, trees and grass sway harder, water gets steeper waves and brighter shore foam, rain leans and snow drives sideways, and the ambient layer plays the wind bed with each gust. It changes only what is drawn and heard on this machine: it is a pure function of the game frame, the scenario name and the session seed, so every player sees the same storm, and it has no effect on play, saves or the network.

A scenario's `[Weather]` section can set `WindStorms=` to `Auto` (the default: storms on the director's schedule while `Type=Auto`), `Yes` (more frequent, also under a pinned `Type`), `Always` (blows without a break, for looking at it) or `No`. The lobby's Active weather rule off also means no wind storm. An ion storm or dust storm takes over from it.

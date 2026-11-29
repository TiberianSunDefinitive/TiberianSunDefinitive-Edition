---
title: Honor the Seed key when a launch file starts a campaign mission
category: internal
release: 26.11.23
targets: []
---

A campaign mission started from a `SPAWN.INI` launch file now starts its random number generator from the `Seed=` key under `[Settings]` when the key is not zero. Two launches of the same mission with the same seed play the same simulation, which makes mission runs repeatable for tests. Before this, only skirmish and multiplayer launches read the key, and a campaign launch always seeded from the clock.

Without the key, or with `Seed=0`, the mission seeds from the clock as before. Missions started from the game's own menus are unchanged, and a saved game still restores the seed it was saved with.

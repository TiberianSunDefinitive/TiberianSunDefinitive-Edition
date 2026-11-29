---
title: Add a network soak launcher, relay and event injector
category: feature
release: 26.11.6
targets: []
---

For testing network play on one machine, `tools/netsoak/run_soak.ps1` starts two or three copies of the game over loopback, each with its own settings and logs, mutes the audio first, and compares what they computed. A relay can drop, delay and reorder their packets, `[Soak] InjectEvery=` in `SPAWN.INI` makes each copy give orders so real commands travel, and the environment variable `OPENTS_HEAP_FILL` fills newly allocated memory with a chosen byte to expose state a constructor forgot to set. None of it changes a normal game.

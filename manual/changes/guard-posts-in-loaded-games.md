---
title: Guarding units return to their post in a loaded game
category: fix
release: 26.12.20
targets: []
---

A unit that was chasing an attacker when a game was saved took the spot it had reached as its new post and never walked back. It returns to its old post now. Saves carry the post from save format `0x000279`; in an older save it still is where the unit stands. This changes the simulation after such a load.

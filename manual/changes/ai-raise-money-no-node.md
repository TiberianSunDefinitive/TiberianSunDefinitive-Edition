---
title: Computer players hunt when no base node is waiting while raising money
category: fix
release: 26.11.1
targets: []
---

A computer player short of money that has no unbuilt base node left treated the missing node as found and queued a refinery node at the wrong place. It now sends its units to hunt instead. This changes the simulation, so such a game differs from earlier builds.

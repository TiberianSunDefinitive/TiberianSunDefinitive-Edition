---
title: Aircraft sent onto water hover there instead of landing on it
category: fix
release: 26.12.3
targets:
- type: system
  id: aircraft-operations
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Under the Definitive rules no aircraft sets down on open water. A second move order given while an aircraft was
already flying a move skipped the landing-zone check, so an Orca ordered onto water twice landed on the water; every
new move order is now checked like the first. An aircraft ordered onto water flies to that spot and hovers there on
guard, fighting what comes in range, for 12 seconds (each new order onto water starts the time again); then, or once
its ammunition is spent, it flies home to a pad or lands on nearby ground. Saves carry the time left.

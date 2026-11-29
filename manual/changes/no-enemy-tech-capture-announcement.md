---
title: Enemy captures of tech structures no longer announced
category: feature
release: 0.2.24
targets:
- type: system
  id: audio-options
  effect: changed
---

The game no longer prints "Enemy captured <name>." or speaks "Enemy has captured
a tech structure." when an opponent captures a neutral tech structure or one
held by another player. A capture that does not involve you is silent. Losing
your own structure to a capture is announced as before: "Our building has been
captured.", "Tech structure lost.", "Construction yard lost." and the like.

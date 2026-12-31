---
title: Keep the previous save if writing fails
category: fix
release: 26.12.21
targets:
- type: format
  id: save-games
  effect: changed
---

When you save over a game, the previous save stays in place until the new one is complete. If the game cannot write the last part, the save fails and you can still load the previous one.

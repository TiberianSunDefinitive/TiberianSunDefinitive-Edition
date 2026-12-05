---
title: Laser fences no longer complete themselves beside a post being built
category: fix
release: 26.12.3
targets:
- type: system
  id: laser-fences
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Under the Definitive rules a laser fence post placed during play no longer lays its fence the moment it is put down.
Before, the whole fence between it and every friendly post in line appeared at once, for free, even while both posts
were still building, and went live in a single frame, killing whatever stood in it. Now the fence between two posts
appears only when both have finished building, grows out from the posts toward the middle, charges up, and goes live
45 game frames later; until then it stops nothing. Fences placed with the map still start complete, and power,
selling, capture and destruction of a post work as before. Saves carry the time each fence section has left to rise.

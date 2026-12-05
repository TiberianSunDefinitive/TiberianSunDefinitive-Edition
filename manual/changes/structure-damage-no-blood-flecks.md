---
title: Damaged bridges, walls and buildings no longer show blood flecks
category: fix
release: 26.12.0
targets:
- type: key
  id: DamageDetail
  effect: changed
---

In the GPU world view a damaged bridge deck, wall, building, tree or rock was covered in dark red specks: the sprite shader gave every damaged structure the look meant for wounded infantry, so the cracks, chips, grime and exposed steel of the structure damage look never showed. Structures now get their own damage look, and only infantry get the red flecks.

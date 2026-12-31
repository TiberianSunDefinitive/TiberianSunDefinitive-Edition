---
title: Soldiers killed by a blast fly through the air
category: feature
release: 26.12.20
targets:
- type: key
  id: InfantryRagdolls
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

A soldier killed by a blast is thrown from it, limp: the joints of his own 3D model carry the movement, his weapon leaves his hands,
and he lies the way he comes to rest. The same body stays until the one the simulation left (`DeadBodies`) is gone, and then
dissolves; that one is not drawn any more, for a soldier who was shot or run over neither. In water he goes under as soon as he
touches it. Structures, walls and cliffs stop him, and he falls over an edge. A soldier without a model tumbles as a sprite and leaves
the old body. Only the picture changes. Living soldiers are knocked back as before, only with `[General] InfantryPhysics=yes`. Every
explosion throws the men it kills (`InfDeath=2` or `3`), and so does a warhead with `Rocker=yes`; a warhead's own `Knockback=`
decides if it has one, and `0` throws nobody. Burning, electrocuted and webbed soldiers are not thrown.

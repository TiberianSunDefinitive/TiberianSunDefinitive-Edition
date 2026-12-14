---
title: Veins flow along their branches and wither from the tips
category: feature
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, the vein patch of a veinhole is now read as a tree of branches that grows out from the monster, and two effects follow it. The branches wander: they bend, merge into thicker trunks near the hole and split again, instead of running out in straight lines. A slow bright crest runs from the hole out along each branch, round corners and into each side branch; thick trunks near the hole carry it strongly and the tips only flicker, with the old slow throb kept underneath so the field does not pulse in step. A new vein cell opens from the side its parent branch is on instead of fading in all at once. When a veinhole is destroyed, its patch darkens from the tips back toward the hole instead of all together, and is fully withered at the same moment as before. The veins still grow and recede exactly as the simulation has them; this is drawing only. Set `VeinFlow=no` in the `[AudioVisual]` section of the rules to turn the crest, the opening and the retraction off.

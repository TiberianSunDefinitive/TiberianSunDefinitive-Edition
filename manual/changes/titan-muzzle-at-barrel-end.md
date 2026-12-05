---
title: The Titan fires from the end of its barrel
category: fix
release: 26.12.1
targets: []
---

The Titan's muzzle flash, its gun-fire animation and the flash of light on the ground appeared a whole barrel length in front of its gun, in the air. The fire point of a unit drawn from sprites with a voxel barrel no longer adds the barrel length past its `PrimaryFireFLH`, which already marks the barrel's tip. The shell still leaves from the same point, so range and damage do not change.

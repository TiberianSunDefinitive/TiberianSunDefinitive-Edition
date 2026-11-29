---
title: Infantry animation
summary: "Settles which sequence an infantry soldier plays while it hovers, stands webbed or stays stuck in an animation."
category: units-movement
keys:
  - InfantryAnimLog
---

A jumpjet soldier that is in the air but not travelling, such as one that took off to hover near a hostile structure, shows its hover sequence until it lands. A soldier caught in a web while it was walking, firing or playing an idle animation stops that animation as soon as it ends, and stands, or lies prone if it was prone, until the web wears off.

With Developer mode on, [`InfantryAnimLog=`](/keys/infantryanimlog/) writes a line to the debug log when an infantry soldier stays in the same non-idle animation for `InfantryAnimLogFrames=` game frames, 300 by default. The line gives the type, mission, animation number and frame, and the cell. Long walks, hovering jumpjets and webbed soldiers are not reported.

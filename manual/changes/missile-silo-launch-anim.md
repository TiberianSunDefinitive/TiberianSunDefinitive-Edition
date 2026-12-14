---
title: Missile silos play their SpecialAnim launch door animation when firing
category: feature
release: 26.12.15
targets:
  - type: system
    id: building-animations
    effect: changed
  - type: key
    id: SpecialAnim
    effect: changed
  - type: key
    id: NukeSilo
    effect: changed
---

A [`NukeSilo=yes`](/keys/nukesilo/) structure that declares [`SpecialAnim=`](/keys/specialanim/) or [`SpecialAnimDamaged=`](/keys/specialanimdamaged/) now plays that animation across its missile launch sequence, pausing [`ActiveAnim=`](/keys/activeanim/) until the launch animation completes so the Nod Missile Silo (`NAMISL`) opens and closes its clamshell blast doors (`NAMISL_A` and `NAMISL_AD`) when firing a Multi-Missile or Chemical Missile.

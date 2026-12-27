---
key: Explodes
scope: overlaytype
label: Explosive overlay
see_also: [BarrelExplode, BarrelDebris, BarrelParticle, AmmoCrateDamage, C4Warhead, ChainReaction]
when_omitted:
  kind: value
  value: "no"
---

```ini title="rules.ini"
[MYBARREL] ; an OverlayType registered in [OverlayTypes]
Explodes=yes
```

An explosion whose center lands in the cell sets the overlay off. There is no strength test, no armor test and no chance roll: the segment is removed, the cell recalculates its passability and zones, anything aiming at it drops the target, and the detonation follows at once — the [`[AudioVisual] BarrelExplode`](/keys/barrelexplode/) animation, area damage of [`[CombatDamage] AmmoCrateDamage`](/keys/ammocratedamage/) with [`C4Warhead`](/keys/c4warhead/) and no owner, one entry from [`BarrelDebris`](/keys/barreldebris/) on a 15% roll, and a [`BarrelParticle`](/keys/barrelparticle/) system on a 25% roll.

That debris roll walks the list in order and stops at the first piece it creates, so at most one piece is ever thrown and later entries are only reached when every earlier one failed its roll.

Each of the four neighboring cells that also holds an explosive overlay receives a `FIRE3` animation four to six frames later. With no `FIRE3` registered in `[Animations]` those cells do not catch fire. The neighbor is not detonated directly; whether the fire goes on to set it off depends on that animation's own [`Damage`](/keys/damage/#scope-animtype). The same fire is laid on explosive neighbors when an [`Explodes=yes`](/keys/explodes/#scope-aircrafttype) structure is destroyed.

This is a separate mechanism from [`ChainReaction=yes`](/keys/chainreaction/), which is what spreads a Tiberium field's own destruction.

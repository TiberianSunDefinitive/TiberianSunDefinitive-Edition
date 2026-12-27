---
title: Add deterministic infantry collision and knockback physics
category: feature
release: 26.12.20
targets:
- type: system
  id: movement-and-terrain
  effect: changed
- type: system
  id: warheads
  effect: changed
---

Vehicles now use deterministic fixed-point collision physics against infantry instead of binary instant-delete squishing (`[General] InfantryPhysics=`, enabled by default under Definitive rules). Heavy crushers and trains reliably crush crushable infantry caught along their centerline (leaving behind faction-accurate `DeadBodies` corpses—or `InfantryExplode` for cyborgs—plus directional crush blood pools, smears, and splatter drops in the GPU World View), glance fender hits sideways with partial damage and stun, shove uncrushable cyborgs, and gently side-step allied troops with zero damage; fast non-crushers on move orders can ram enemy infantry sideways with suspension rock and speed dip. Radial blasts (`WarheadTypeClass::Knockback=`, auto-derived for rocker HE blasts, wide explosions, and crusher-roller bites) launch soldiers through a piggyback `KnockbackLocomotionClass` with wall-slam damage, cliff/bridge drops, water splashes, and ice/mud/dry slide friction. In the GPU World View, `[Video] InfantryRagdolls=` renders airborne tumbling, skids, blood on touchdown, and persistent resting corpses without affecting simulation state.

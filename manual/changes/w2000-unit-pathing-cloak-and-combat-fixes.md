---
title: Multi-Engineer rules, harvester scatter and alert cooldown, pip wrapping, spawned loss flags, and unit/AI fixes
category: fix
release: 26.12.6
targets:
  - type: key
    id: HarvesterUnderAttackThrottleTime
    effect: added
  - type: key
    id: PipWrap
    effect: added
  - type: key
    id: Spawned
    effect: added
  - type: key
    id: EngineerCaptureLevel
    effect: changed
  - type: key
    id: EngineerDamage
    effect: changed
  - type: system
    id: capture
    effect: changed
  - type: system
    id: cloaking
    effect: changed
  - type: system
    id: aircraft-operations
    effect: changed
  - type: system
    id: destruction-and-debris
    effect: changed
  - type: system
    id: production
    effect: changed
---

Fixes gameplay mechanics, pathing, cloaking, capture, and INI parity across units and AI:

- **Multi-Engineer (`EngineerMulti`)**: restores active pre-Firestorm defaults (`EngineerCaptureLevel=0.25`, `EngineerDamage=1/3`) including Firestorm `(1.0, 0.0)` normalization, uses `EngineerCaptureLevel`/`EngineerDamage` down to an `EngineerCaptureLevel / 2` floor instead of `ConditionRed`, and exempts indestructible targets.
- **Harvesters & mods**: adds `[AudioVisual] HarvesterUnderAttackThrottleTime` (minutes, default `0`) to rate-limit harvester attack alerts; scatters destroyed harvester cargo proportionally across carried Tiberium types (`HarvScatter` Hamilton allocation across center + 8 neighbors); adds `[TechnoType] PipWrap` (default `0`) for multi-tier `PipScale=Ammo` pips and `Spawned=yes` to suppress EVA loss announcements; resolves harvester tunnel priority yield and wheeled/`BGGY` drive rolling direction.
- **Cloak, spies, carryalls & jumpjets**: enforces `CloakStop` movement consistency and adjacent enemy `Sensors` recloak blocking (`CloakRules`); fixes observer-view spy disguise visibility (`SpyDisguise`); fixes carryall pickup contact revalidation, non-repair dock rejection, and loaded altitude (`CarryallRules`); preserves jumpjet destination queuing when `WalkLocomotion` is mid-step (`JumpjetQueue`).
- **Combat, production & AI**: preserves auto-target lock while reloading/turning across all weapon slots (`AutoTarget`), refines engineer click toggle vs repair action, cliff leap A* reachability, powered plug upgrade power accounting, sale survivor counts, AI production capacity checks, undeploy move queuing, `AnimTypeClass` `StopSound`/`RandomRate` inheritance, and `InfantryTypeClass` `CollateralDamageCoefficient=0.66` / visceroid chance parity.

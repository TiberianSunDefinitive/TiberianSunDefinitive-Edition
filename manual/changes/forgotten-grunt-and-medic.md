---
title: Mutant Grunt variant and Tiberium-only Forgotten Medic healing
category: feature
release: 26.12.20
targets:
- type: system
  id: warheads
  effect: changed
- type: system
  id: production
  effect: changed
---

The Forgotten soldier build pool (`RuleGate::Mutant_Soldier_Variants`) now includes `MGRUNT` (Mutant Grunt) alongside `MUTANT`, `MWMN`, and `MUTANT3` for an equal four-way random pick when `MGRUNT` is defined in the active ruleset. Classic rulesets that do not define `MGRUNT` skip it automatically.

Warheads gain `TiberiumHealOnly=yes` (default `no`, read from the active ruleset on every load and hashed into the sync CRC when enabled). A negative-damage healing weapon using a `TiberiumHealOnly=yes` warhead only targets, shows heal cursors for, auto-heals, and applies healing to infantry with `TiberiumHeal=yes` or the veteran Tiberium-heal ability (`TechnoClass::Is_Tiberium_Healable`). Normal human infantry cannot be healed by it.

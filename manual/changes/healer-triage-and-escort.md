---
title: Triage wounded allies and persist healer escorts across attack-move and re-micro
category: feature
release: 26.12.18
targets:
- type: system
  id: target-selection
  effect: changed
- type: system
  id: repair
  effect: changed
---

Medics, Mobile Repair Vehicles, and repair- or medic-configured IFVs now classify treatable targets from their healing warhead, rank every wounded occupant of scanned cells by missing health, `ConditionRed` urgency, combat engagement, unit value, and Tiberium hazard avoidance, and preempt safe patients when a nearby ally enters `ConditionRed`. Guarding healers walk out to patients within `HealerGuardRange` and return to their post once everyone is treated; escorts now start on group Attack-Move and Patrol orders, persist when the escorted cohort is re-microed, trail behind the cohort opposite the threat centroid, and hold a persistent shadow post when `Ctrl+Alt` area-guarding an allied ground unit.

---
title: Enable Trigger leaves an enabled trigger's countdown running
category: balance
release: 26.11.3
breaking: true
migration:
- To restart the countdown of a trigger that is already enabled, run Disable Trigger on it before Enable Trigger, or set `EnableTriggerKeepsTimer=no` in `[General]`.
targets:
- type: action
  id: TACTION_ENABLE_TRIGGER
  effect: changed
- type: key
  id: EnableTriggerKeepsTimer
  effect: added
credit: [ZivDero, Rampastring]
---

Under the Definitive rules, Enable Trigger no longer restarts the Elapsed Time or Random Delay countdown of a trigger that is already enabled. `EnableTriggerKeepsTimer=no` in `[General]` restores the restart; the original rules always restart it. This changes the simulation under the Definitive rules.

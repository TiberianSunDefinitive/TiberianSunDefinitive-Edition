---
key: EnableTriggerKeepsTimer
summary: Lets Enable Trigger leave a trigger that is already enabled, and its running countdown, alone.
see_also: ["system:trigger-springing"]
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules, [Enable Trigger](/mapping/actions/taction-enable-trigger/) skips a trigger that is already enabled, so an Elapsed Time or Random Delay countdown in progress keeps running. To restart one, run Disable Trigger on it first. `no` makes Enable Trigger reload the countdown of every trigger of the named type, enabled or not, as the original game does.

The original rules always reload the countdown and ignore this key. Every machine in a network game reads the value from the same rules, so it cannot differ between players.

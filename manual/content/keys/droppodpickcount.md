---
key: DropPodPickCount
summary: Overrides how many units a drop-pod superweapon selects and delivers per firing.
see_also: ["system:drop-pods", "system:superweapons"]
when_omitted:
  kind: value
  value: "0"
---

Read on a SuperWeaponType. A value of `0` uses the default drop-pod count from `[General]`; a positive integer picks that many passengers from the configured drop-pod pool.

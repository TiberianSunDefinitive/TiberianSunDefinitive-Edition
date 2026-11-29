---
key: MinDamage
scope: warheadtype
label: "Warhead minimum damage"
summary: "The least damage a hit of this warhead deals to a target close to the impact."
when_omitted:
  kind: context-dependent
  note: "Below zero, the warhead uses the global MinDamage in [CombatDamage]."
---

A value of zero or more replaces the global [`MinDamage`](/keys/mindamage/#scope-global-rules) for hits of this warhead. The default is -1, and no smaller value is kept.

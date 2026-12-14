---
key: CrateLifeScale
scope: global-rules
label: "Random crate life scale"
see_also: [CrateRegen, "system:crates"]
when_omitted:
  kind: value
  value: "1"
---

Read from `[CrateRules]`. A random crate lives a random time between half a minute and two minutes for each minute of [`CrateRegen`](/keys/crateregen/), as in Tiberian Sun; this figure multiplies both ends. `1` keeps the original life, `1.25` (the Definitive rules) makes it a quarter longer. A value of zero or less, or one that does not read as a number, gives `1`; others are clamped to `0.1` to `20`. It changes the simulation, so every player in a match needs the same rules.

---
key: Verses
summary: The percentage of a weapon's damage the warhead delivers against each armor class, in armor order.
see_also: ["system:ai-base-building", "system:target-selection"]
when_omitted:
  kind: value
  value: "100%,100%,100%,100%,100%"
  note: The default is applied whenever the warhead's section is present without the key, so a later file that carries the section and omits the key restores full damage against every armor class.
---

Entries are read in the [armor class](/reference/enums/armor/) order `none`, `wood`, `light`, `heavy`, `concrete`, and a plain fraction is accepted in place of a percentage. The `heavy` percentage is also what [a base defense's anti-air and anti-armor values](/systems/ai-base-building/#base-defenses) are computed from, and the `none` percentage its anti-infantry value, so lowering a defense weapon's effect against one armor class lowers the rating the computer weighs it by.

A list of one to four entries sets only the classes it reaches; each later class keeps the value it had before, `100%` or an earlier file's entry. The game no longer stops while reading such a list.

:::caution[The ARTYHE warhead ignores this outside campaigns]
Outside campaign games the warhead named `ARTYHE` has its whole table replaced by hard-coded values, discarding the authored entries.
:::

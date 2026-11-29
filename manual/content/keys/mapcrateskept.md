---
key: MapCratesKept
summary: Keeps the crates a map draws into its overlay layer in skirmish and network games.
see_also: ["system:crates", Crate]
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules, an overlay with [`Crate=yes`](/keys/crate/) that a map places in its overlay layer is kept in every game type, and the match's Crates option governs random crates only. A map that should hand out no crate must leave the overlay out. `no` discards such overlays outside a campaign as the map is read, as the original game does.

The original rules always discard them and ignore this key. Every machine in a network game reads the value from the same rules.

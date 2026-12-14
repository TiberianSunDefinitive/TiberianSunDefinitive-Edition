---
key: BuildingEliteBonuses
summary: The abilities every trainable building type gains at Elite, on top of the Veteran list while rank bonuses are on.
see_also: ["system:veterancy", "RankBonuses", "BuildingVeteranBonuses", "EliteBonuses"]
when_omitted:
  kind: value
  value: ""
---

Read from `[General]` as a comma-separated list of ability tokens, parsed like [`VeteranAbilities`](/keys/veteranabilities/) (no spaces after the commas; an unknown token such as `none` is dropped, so `none` gives an empty list). While [`RankBonuses=yes`](/keys/rankbonuses/), each building type with [`Trainable=yes`](/keys/trainable/) adds this list to its own [`EliteAbilities`](/keys/eliteabilities/) at the start of a match. A type whose own section names [`EliteBonuses`](/keys/elitebonuses/) takes that list instead. The type's own abilities stay. [The rank bonus table](/systems/veterancy/#rank-bonuses) gives the Definitive rules' lists.

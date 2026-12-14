---
key: RankBonuses
summary: Switches the rank bonus lists of the rules on or off.
see_also: ["system:veterancy", "InfantryVeteranBonuses", "VeteranBonuses", "RankBonusesGrantedVeterancyCap"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[General]`. With `yes`, every type that can earn a rank ([`Trainable=yes`](/keys/trainable/)) adds its class's bonus lists ([`InfantryVeteranBonuses`](/keys/infantryveteranbonuses/) and the seven keys beside it) to its own [`VeteranAbilities`](/keys/veteranabilities/) and [`EliteAbilities`](/keys/eliteabilities/) at the start of each match, so a Veteran or Elite fights better as the [rank bonus table](/systems/veterancy/#rank-bonuses) says. With `no` the lists stay in the file but nothing is added, and every type keeps only its own lists.

The Definitive rules set `yes`. The original rules name no bonus lists, so the key changes nothing there. A map's own `[General]` can set it too. A game mode can turn the bonuses off for its matches whatever this key says: Horde Defence does (`RankBonuses=no` in its `MODES.INI` section).

The Armory ladder follows the same switch. With the bonuses on, a house needs [`RankBonusesGrantedVeterancyCap`](/keys/rankbonusesgrantedveterancycap/) Armories (three in the Definitive rules) to make new units Elite; with them off, by this key or by the mode, [`GrantedVeterancyCap`](/keys/grantedveterancycap/) applies as read (two in the Definitive rules, as in 26.12.12).

The bonuses are added once, when the match starts. A saved game keeps the ability lists it was played with, so changing the key does not change a game that is loaded; the same goes for the Armory count.

---
key: GrantedVeterancyCap
summary: How many levels of granted veterancy count, and how many make a new unit Elite.
see_also: ["system:veterancy", "VeteranCap", "RankBonusesGrantedVeterancyCap"]
when_omitted:
  kind: value
  value: "2"
---

Read from `[General]`. A house adds up the `GrantsVeterancy=` levels of the finished, powered buildings it holds (the Definitive rules give each Civilian Armory one level) and counts at most this many. A newly produced unit that can earn a rank starts Elite when the count reaches this value and the value is `2` or more, and Veteran when the count is at least one but lower. `1` therefore stops at Veteran, and `0` turns granted veterancy off. The rank never exceeds [`VeteranCap`](/keys/veterancap/).

The Definitive rules keep `2`: one Armory makes new units Veteran and two make them Elite. That is the ladder of a match without rank bonuses. While [`RankBonuses=yes`](/keys/rankbonuses/) and the mode allows them, the start of each match replaces this value with [`RankBonusesGrantedVeterancyCap`](/keys/rankbonusesgrantedveterancycap/), which the Definitive rules set to `3`: one or two Armories make Veteran, three make Elite, and a fourth adds nothing.

---
key: RankBonusesGrantedVeterancyCap
summary: How many levels of granted veterancy make a new unit Elite while rank bonuses are on.
see_also: ["system:veterancy", "GrantedVeterancyCap", "RankBonuses"]
when_omitted:
  kind: computed
  note: "Unset: GrantedVeterancyCap applies with the bonuses on as well."
---

Read from `[General]`. When a match starts with rank bonuses on ([`RankBonuses=yes`](/keys/rankbonuses/) and a mode that allows them), this value replaces [`GrantedVeterancyCap`](/keys/grantedveterancycap/) for that match, so the Armory ladder belongs to the bonuses: a house's granted veterancy levels count up to it, a new unit starts Elite when they reach it (and it is `2` or more) and Veteran below that. With the bonuses off, by the key or by the mode (Horde Defence), `GrantedVeterancyCap` applies as read.

The Definitive rules set `3`: with the bonuses on, one or two Civilian Armories make new units Veteran and three make them Elite; with them off, `GrantedVeterancyCap=2` keeps the ladder of 26.12.12, where two make Elite. A saved game keeps the count it was played with.

```ini title="YRPARITY.INI"
[General]
RankBonuses=yes
RankBonusesGrantedVeterancyCap=3
```

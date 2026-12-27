---
key: PowersUpToLevel
summary: How many upgrade slots the plug consumes at once, or -1 for one slot in the next free position.
when_omitted:
  kind: value
  value: "-1"
---

At `-1` the plug takes the next free slot and may be installed on a host that already carries plugs, up to the host's [`Upgrades`](/keys/upgrades/) count.

A value of `1`, `2` or `3` instead fills that many slots in one placement, and installation is then accepted only on a host with no plugs at all — the value counts slots to consume, it does not name the slot to occupy. Any other value refuses installation outright.

Only the highest slot filled records the plug, so its [`Power=`](/keys/power/#scope-buildingtype), weapon and superweapon count once however many slots it consumed. Removing the plug frees every slot it filled, but one sold from beneath a later plug frees only one of them until that later plug goes too. The slots filled are capped at the host's `Upgrades` count, except on the type [`WallTower`](/keys/walltower/) names, which takes a plug with all its slots whatever that count is.

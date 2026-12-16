---
key: Landmine
summary: "Whether the structure type is a land mine that soldiers lay."
when_omitted:
  kind: value
  value: "no"
---

The mine goes off when a hostile ground vehicle comes within [`LandmineRange`](/keys/landminerange/) and takes [`LandmineDamage`](/keys/landminedamage/) off each hostile vehicle in that range. Soldiers, aircraft, structures and friendly vehicles neither set it off nor are hurt, and everything on the ground can pass over it. It is not armed until its buildup has played. A soldier type lays it when its [`MineType`](/keys/minetype/) names it.

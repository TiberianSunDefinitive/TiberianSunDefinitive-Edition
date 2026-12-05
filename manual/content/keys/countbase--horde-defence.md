---
key: CountBase
scope: horde-defence
label: "Horde soldiers"
when_omitted:
  kind: value
  value: "16"
---

Read from `[HordeDefence]`, held between 0 and 1000. CountBase is the number of soldiers level 1 brings before the difficulty and player scaling: the soldiers of level L are round(D x CountBase x (1 + `CountGrowthPerMille` / 1000)^(L - 1) x (1 + `PlayerScalePercent`% x (P - 1))), with D the difficulty percent and P the players. With `CountGrowthPerMille=0` they are round(D x (CountBase + `CountPerLevel` x L + `CountSquarePerMille` x L^2 / 1000) x (1 + `PlayerScalePercent`% x (P - 1))).

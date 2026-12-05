---
key: CountGrowthPerMille
scope: horde-defence
label: "Horde growth"
when_omitted:
  kind: value
  value: "120"
---

Read from `[HordeDefence]`, held between 0 and 1000. Each level brings CountGrowthPerMille thousandths more soldiers than the one before: the soldiers of level L are round(D x `CountBase` x (1 + CountGrowthPerMille / 1000)^(L - 1) x (1 + `PlayerScalePercent`% x (P - 1))), with D the difficulty percent and P the players, and never more than 1,000,000. With 120 (+12% a level) solo Normal brings 16 soldiers at level 1, 44 at level 10, 138 at level 20 and 428 at level 30. With 0 the count follows the older formula round(D x (`CountBase` + `CountPerLevel` x L + `CountSquarePerMille` x L^2 / 1000) x (1 + `PlayerScalePercent`% x (P - 1))).

---
key: LivingCap
scope: horde-defence
label: "Horde soldiers"
when_omitted:
  kind: value
  value: "200"
---

Read from `[HordeDefence]`. At most LivingCap + `LivingCapPerPlayer` x (P - 1) horde soldiers are on the map at once, no more than `LivingCapMax`, scaled by [`LivingCapPercent`](/keys/livingcappercent/) for the difficulty and never above 2048. The rest wait in the queue and count in ENEMIES LEFT.

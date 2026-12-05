---
key: VehicleLivingCap
scope: horde-defence
label: "Horde vehicles"
when_omitted:
  kind: value
  value: "24"
---

Read from `[HordeDefence]`. At most VehicleLivingCap + `VehicleLivingCapPerPlayer` x (P - 1) horde vehicles are on the map at once, no more than `VehicleLivingCapMax`, scaled by [`LivingCapPercent`](/keys/livingcappercent/) for the difficulty and never above 256. The rest wait for a free place and count in ENEMIES LEFT.

---
key: MinProductionSpeed
summary: The floor the low-power production multiplier is held to.
see_also: ["system:power"]
when_omitted:
  kind: value
  value: ".5"
---

A house short of power builds at a multiplier taken from its power fraction, and build time is divided by that multiplier — `0.5` doubles it. This value is the floor that multiplier is raised to, so it fixes the worst production speed a shortfall can cause. Raising it to `1` removes the production penalty entirely.

A value at or below [`WorstLowPowerBuildRateCoefficient`](/keys/worstlowpowerbuildratecoefficient/) changes nothing, because [the production table](/systems/power/#production) never drops below that value.

:::caution[Values above 1 speed up every house]
The floor also applies at full power. With `MinProductionSpeed=2`, every house builds in half the time, whether or not it is short of power.
:::

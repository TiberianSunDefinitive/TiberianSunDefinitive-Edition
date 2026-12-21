---
key: IceDestructionEnabled
scope: scenarios
summary: Controls whether wall-destroying or fire explosions can crack ice in this scenario.
see_also: [IceStrength, IceGrowthEnabled]
when_omitted:
  kind: value
  value: "yes"
---

Set under `[Basic]` in a scenario file. When set to `no`, explosions do not crack ice tiles. Existing warhead and high-bridge restrictions still apply when enabled.

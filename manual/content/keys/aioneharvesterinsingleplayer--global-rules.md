---
key: AIOneHarvesterInSingleplayer
scope: global-rules
summary: "Caps AI harvesters per refinery at 1 in singleplayer campaign missions."
when_omitted:
  kind: value
  value: "yes"
---

When set to `yes`, singleplayer campaign AI houses target 1 harvester per refinery regardless of difficulty or `[AI] HarvestersPerRefinery`. When set to `no`, campaign AI houses follow `[AI] HarvestersPerRefinery` or the difficulty defaults (`2,2,1`). Skirmish and multiplayer games ignore this flag.

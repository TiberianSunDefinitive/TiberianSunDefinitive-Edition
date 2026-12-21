---
key: HarvestersPerRefinery
scope: global-rules
summary: "Difficulty-indexed target number of AI harvesters per refinery."
when_omitted:
  kind: value
  value: "2,2,1"
---

Comma-separated integers indexed by difficulty (`Easy`, `Normal`, `Hard`). Out-of-range difficulties clamp to the first or last entry, and negative entries clamp to `0`. Singleplayer campaign missions override this target to `1` while `[AI] AIOneHarvesterInSingleplayer` is `yes`.

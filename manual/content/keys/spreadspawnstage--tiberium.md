---
key: SpreadSpawnStage
scope: tiberium
summary: "Growth stage assigned to newly spread Tiberium."
when_omitted:
  kind: computed
  note: "Classic and non-organic spread spawn at stage 5 (clamped to FrameCount - 1); organic growth uses its bud stage."
---

When set to a non-negative integer, newly spread Tiberium starts at this stage clamped to `[0, FrameCount - 1]`. Negative or omitted values retain stock spawning behavior.

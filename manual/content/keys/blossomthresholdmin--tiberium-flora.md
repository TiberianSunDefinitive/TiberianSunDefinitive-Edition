---
key: BlossomThresholdMin
scope: tiberium-flora
label: Minimum exposure for blossom-tree mutation
when_omitted:
  kind: value
  value: "4800"
---

Read from `[TiberiumFlora]` in `rules.ini` (clamped to at least `1`). Sets the lower bound of the per-object random Tiberium exposure threshold required for a Stage 2 crystallized 1x1 terrain object (such as a dead or crystallized tree without an explicit `TiberiumMutatesTo` successor) to mutate into a Riparius blossom tree (`TIBTRE01`–`TIBTRE03`, or another non-veinhole 1x1 `IsTiberiumSpawn` terrain type). When a Stage 2 tree first accumulates a sample meeting `MinSample`, its personal threshold is chosen uniformly between `BlossomThresholdMin` and `BlossomThresholdMax`.

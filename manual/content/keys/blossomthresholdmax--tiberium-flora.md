---
key: BlossomThresholdMax
scope: tiberium-flora
label: Maximum exposure for blossom-tree mutation
when_omitted:
  kind: value
  value: "12000"
---

Read from `[TiberiumFlora]` in `rules.ini` (clamped to at least `BlossomThresholdMin`). Sets the upper bound of the per-object random Tiberium exposure threshold required for a Stage 2 crystallized 1x1 terrain object without an explicit `TiberiumMutatesTo` successor to mutate into a Riparius blossom tree (`TIBTRE01`–`TIBTRE03`). When the tree's accumulated exposure reaches its threshold and no other unit occupies the cell with conflicting infantry sub-position bits, it swaps in place into a blossom tree.

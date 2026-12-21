---
key: MinSpreadStage
scope: tiberium
summary: "Lowest growth stage from which a Tiberium cell may spread to neighbors."
when_omitted:
  kind: computed
  note: "Uses the legacy threshold (OverlayData > HeapID / 2)."
---

When set to a non-negative integer, spreading is permitted once `OverlayData >= MinSpreadStage` (inclusive). Negative or omitted values retain the legacy `OverlayData > HeapID / 2` rule.

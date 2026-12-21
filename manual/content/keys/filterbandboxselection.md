---
key: FilterBandBoxSelection
summary: Enables filtering of types marked with FilterFromBandBoxSelection=yes from drag-box selections.
see_also: [FilterFromBandBoxSelection, BoxSelectSkipsHarvesters]
when_omitted:
  kind: value
  value: "yes"
---

With this enabled in `[Options]` of `sun.ini`, drag-box selection leaves types flagged with [`FilterFromBandBoxSelection`](/keys/filterfrombandboxselection/) out of mixed selections. Hold Alt during a drag to bypass the filter for that selection.

The Controls options page exposes this switch as Filter box selection. It affects only the player's local drag-box selection; `SelectView` and the simulation state are unchanged.

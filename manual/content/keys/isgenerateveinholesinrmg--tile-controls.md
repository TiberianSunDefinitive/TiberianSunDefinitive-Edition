---
key: IsGenerateVeinholesInRMG
scope: tile-controls
summary: "Controls whether the random map generator places veinholes for this theater."
when_omitted:
  kind: context-dependent
  note: "Defaults to yes for TEMPERATE and no for SNOW and other theaters."
---

Overrides the random map generator's per-theater veinhole toggle in the theater control file's `[General]` section. Does not alter Tiberium generation or map acceptance rules.

---
key: CellSpread
scope: warheadtype
summary: Blast radius in cells using linear PercentAtMax falloff instead of Spread.
see_also: [PercentAtMax, ExplosionEdgeInclusive, Spread]
when_omitted:
  kind: value
  value: "-1"
---

A non-negative radius in cells replaces the legacy `Spread` divisor and 3x3 cell sweep with a circular radius of `CellSpread * CELL_LEPTON_W` leptons, an inclusive edge check, nearest-occupied-cell distance for buildings, and linear falloff toward `PercentAtMax`. Omitted, negative, or non-finite values keep legacy `Spread` behavior.

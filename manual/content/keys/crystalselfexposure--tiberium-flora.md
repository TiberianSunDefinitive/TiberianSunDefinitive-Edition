---
key: CrystalSelfExposure
scope: tiberium-flora
label: Self-exposure added by crystallized flora
when_omitted:
  kind: value
  value: "36"
---

Read from `[TiberiumFlora]` in `rules.ini` (clamped to at least `0`). Added to each Tiberium exposure sample of a Stage 2 crystallized terrain object that has a valid next mutation (`TiberiumMutatesTo` or eligible Riparius blossom-tree conversion). Because this bonus is added even if nearby Tiberium is harvested away, crystallized trees continue progressing slowly toward their final Riparius blossom stage once `CrystalSelfExposure` meets or exceeds `MinSample`. In a theater with [an `[Undergrowth]` section](/keys/enabled/#scope-tiberium-flora) nothing is added.

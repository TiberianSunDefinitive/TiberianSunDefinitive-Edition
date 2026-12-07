---
key: RunwayThresholdOffset
summary: Longitudinal distance offset in leptons along RunwayFacing from docking center to runway touchdown threshold.
see_also: ["system:aircraft-operations"]
when_omitted:
  kind: value
  value: "-160"
---

Signed offset in leptons along the [`RunwayFacing`](/keys/runwayfacing/) axis relative to the [`Airstrip=yes`](/keys/airstrip/) docking coordinate used as the touchdown target point at the end of the final glide slope before ground rollout onto the apron.

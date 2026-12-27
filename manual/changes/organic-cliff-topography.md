---
title: Organic cliff topography, anti-repetition, multi-lobe half plateaus, and post-slope reachability rollback
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Random maps under the Definitive ruleset now break up repetitive cliff walls and rigid plateau silhouettes while preserving straight escarpments for ramps, tunnels, elevated bridges, landslides, and stepped bands.

- Region cliff contours are partitioned into alternating feature stretches (about 55-65% of the perimeter, keeping 10-20 cell smooth runs with a 6-cell low-ground runout) and sheer stretches (about 35-45%). Sheer stretches receive domain-warped contour perturbation and morphological smoothing, cap straight walls at 9 cells, and break 45-degree staircases longer than 4 steps. Symmetric maps symmetrize the continuous field before quantization so opposite sides match exactly.
- `MapClass::Place_Cliff` routes variant choices through a contour-ordered sliding window (`RMGCliffTile::HistoryPicker`), eliminates adjacent and two-step variant repeats, mixes 2-cell and 1-cell straight cliff pieces in irregular cadence, and unlocks dormant cliff variants `CLIFF03/04` and `CLIFF19/20` on sheer stretches.
- The GPU terrain renderer extends step-pattern picture selection (`PictureRow::Pick_Step`) to full cliffs, half-cliff rock, and rock slopes, reducing visible texture repetition along angled cliff runs with no simulation impact.
- Half-height plateaus use multi-lobe rounded-octagonal outlines with guaranteed straight ramp faces, and foothills use pre-symmetrized two-octave isotropic value noise modulated by distance to escarpments.
- `RMG_Lay_Slopes` records per-run cell snapshots and verifies reachability with `Judge_Land` afterward, rolling back newly placed slope, foot, landslide, or stepped-escarpment runs in reverse order if any run cuts off a player start or exceeds the unreachable-land limit.
- Classic, CnCNet, unmended, and World Domination Tour seeds are unchanged.

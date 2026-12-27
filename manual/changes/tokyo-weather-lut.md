---
title: Tokyo autumn Blue-Zone weather and 3D colour-grading LUTs
category: feature
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: system
  id: rendering
  effect: changed
---

Added the weather environment (`ENV_TOKYO` / `BIOME_TOKYO`) and real-time 3D colour-grading LUT pipeline (`code/colorlut.h`) for the Tokyo autumn Blue-Zone theatre:

- **Autumn Blue-Zone weather:** tumbling multi-hue maple, ginkgo, and zelkova leaves (`Autumn leaves`), cool silver-blue morning `Harbor mist`, clean neutral-cool *akisame* `Autumn rain`, and brisk Pacific `Typhoon squall` fronts — with zero Tiberium spores, mire gas, dust storms, or automatic ion storms.
- **Real-time 3D colour-grading LUTs:** smooth time-of-day and wetness blending across Harbor Dawn, Autumn Day, Vermilion-Indigo Dusk, and Rainy Neon Night in `fs_worldfx_scene.sc`, protecting bright neon signage, Tiberium crystals, and house colours from muddying or fog washout, with optional `HD\Terrain\TKY\lut_*.cube` override support and `VIEWDIAG_OFF_COLOR_LUT` (`4194304`) for diagnostic A/B checks.
- **Zero impact on existing theatres:** Tundra, Taiga, Temperate, Desert, Mutated, and Pacific Northwest remain unchanged.

---
title: Add logged forest patches and slash piles to random maps
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Random maps of a theater that defines the logged forest tile sets (`[TileSet0190]` to `[TileSet0192]`) and terrain objects now generate one to four felled clearings after `Generate_Vegetation` and before the creeks. Each clearing lays felled ground, a three-by-three mud landing, ruts toward the nearest dirt road (or staying inside a forest-edge patch), a second three-cell-wide way out, a straight wall of bare-trunked edge trees, closed slash piles/log decks/snags/giant stumps, derelict machines on non-symmetric maps, and low stumps/logs/limbs (plus seedling rows and extra fireweed on older patches, thinned near Tiberium).

The pass uses its own whole-number random stream (`seed ^ 0x4C4F4753`), prefers patches within 24 cells of a placed sawmill (`PTMILL*` / `PTSAW*`), keeps 18 cells from starts and 6 from Tiberium, checks two-cell-wide connectivity after each closed piece and across the whole map before keeping a patch, and skips cleanly with no RNG impact in Classic, WDT, or theaters without the logging art. On symmetric maps every copy is laid equally or none is, machines are omitted, and directional pieces swap to their sisters on four-way maps (`PDECK01` is omitted on four-way maps when `PDECK02` is not loaded).

`RMG_OUTPUT_REVISION` is raised from 26 to 27. Multi-cell shootable terrain blocks (`Occupation_Bits == 7`, foundation larger than 1x1) now receive block depth and soil in `Is_Block` even when not `Immune`.

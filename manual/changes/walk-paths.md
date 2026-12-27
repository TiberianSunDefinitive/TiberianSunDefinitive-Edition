---
title: Replace random-map footpaths with winding Pacific Northwest walk paths
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
---

Random maps in theaters that load walk-path sets 200 to 204 (tiles 6000 to 6399: `WPATH`, `WPATR`, `WPATG`, `WPATS`, `WPATF`) replace set 105 footpaths with winding dirt-and-gravel walk paths that fork, occasionally loop, open into clearings (with optional `WPFIRE01`, `PNWBNCH01`, or `PNWTABL01` furnishings where way stays open), and join straight roads, tunnel floors, small bridges, and sea paths cleanly.

Walk paths are painted ground rather than roads: units move at the underlying ground speed (`Path_Ground`), buildings and pavement may be placed on level path cells, craters remove them, rain pools behave as plain ground, and undergrowth and procedural low plants keep clear. Sets 201 to 204 share the HD pictures of `WPATH`, and ground role 17 (`ROLE_PATH`) blends its `trail` and `grit` sheets across cell borders by slow map noise. Sets 190 to 192 (tiles 5400 to 5459) stay reserved for logged forests.

Engine path generation is gated behind Definitive Edition, mended random maps, non-WDT mode, and all five walk-path sets loaded, using its own random stream (`terrain_seed ^ 0x50415448`) and bumping `RMG_OUTPUT_REVISION` to 27. Classic maps, existing maps using set 105, and theaters without walk-path sets are unchanged.

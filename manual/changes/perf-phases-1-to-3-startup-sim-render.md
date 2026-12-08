---
title: Startup PSO caching, bit-exact simulation accelerators, and GPU sprite/culling optimizations
category: performance
release: 26.12.11
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: map-visibility
    effect: changed
  - type: system
    id: route-search
    effect: changed
  - type: system
    id: target-selection
    effect: changed
  - type: system
    id: v2-hud
    effect: changed
---

Accelerates startup, large-battle simulation, and GPU world rendering while preserving bit-exact `FCRC` determinism across campaign, skirmish, save/load, and high-density scenes (`psocache.cpp`, `bgfxbackend.cpp`, `gputerrain.cpp`, `simcache.cpp`, `simopt2.h`, `aivision.cpp`, `wallsight.cpp`, `combat.cpp`, `techno.cpp`, `astar.cpp`, `gpusprite.cpp`, `gpuspritebatch.h`, `tactical.cpp`, `drawcull.h`, `unitind.cpp`, `unitindlogic.h`):

- **Startup & capture throughput**: persists bgfx Direct3D 12 and Vulkan shader pipeline state objects to a versioned disk cache under `Cache\PsoCache`, deduplicates startup terrain-field updates during tileset loading, and writes PNG/PCX screenshots on a dedicated background worker thread without stalling frame submission.
- **Bit-exact simulation accelerators**: adds O(1) stamp-grid AI vision tracking with a 16×16 wall-chunk occupancy counter, compact airborne and top-layer object sub-lists for air/explosion scans, exact distance-bound ring pruning in `Greatest_Threat` and `MISSION_HUNT` 16×16 sectors, and a 512×512 `AStarClass` heuristic table with a bounded 2-way LRU walk-cost memo cache.
- **World rendering & indicator pool**: consolidates `GpuSprite` world draw submissions via 64×64 screen-space tile-wave batching while hoisting invariant uniforms and textures, adds coarse frustum culling in `Draw_Objects` (with dynamic interpolation lag and subterranean bounds) plus empty `Video_Ui_Scope` skipping, and expands the `UnitInd` indicator pool to 8,192 entries with wraparound-safe oldest-quarter eviction and zero-allocation text lookups.

---
title: Cliff ghost-slab depth, slow sinking vehicle hulls, irregular building debris, tree fire detail, and FX depth
category: fix
release: 26.12.9
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: destruction-and-debris
    effect: changed
  - type: key
    id: VehicleDestruction
    effect: changed
---

Improves destruction physics, cliff collapse sorting, tree fire fidelity, and ground FX depth occlusion (`gputerrain.cpp`, `cliffmath.h`, `vs_gputerrain.sc`, `vehicledeathmath.h`, `collapsefx.cpp`, `collapsemath.h`, `shaderfx.cpp`, `shaderfx.h`, `fs_gpusprite.sc`, `fs_cfx.sc`, `infantry.cpp`):

- **Cliff collapse ghost-slab flag/depth restoration**: moves `TERRAIN_FLAG_ROCK_FACE` (`1024.0`) onto `inst.Shade` (`i_data2.y`), keeping `i_data2.z` unobstructed for cliff-ghost bits, increases `DEPTH_BIAS` (`2.0 -> 8.0`), and computes per-slab `slab_depth` so collapsing cliff slabs sort cleanly ahead of replacement slopes.
- **Slow ground-sinking & fading vehicle hulls**: updates solid-land vehicle, mech, and walker carcasses (`Evaluate_Husk_Timeline`) to linger `5.75 s` (`HUSK_LINGER_S`), then smoothly sink (`Smoothstep01`, up to `24 px` / `22 px` for walkers) and alpha-fade (`Dissolve_Fade_Flags`) over `5.25 s` (`HUSK_DISSOLVE_S`, or `0.65 s` when occupied).
- **Irregular fractured building debris**: replaces rectangular sprite cutouts (`SpriteChunk`) with palette-sampled irregular masonry, steel, wood, and Tiberium crystal `DebrisFragment` shards (`Draw_Debris_Fragments`, sun-lit `GPU_CFX_SOIL`/`GPU_CFX_SHARD`), and adds staggered multi-band downward structural shatter for `COLLAPSE_BLOWOUT`.
- **High-resolution tree fire char fissures and crown flames**: upgrades `Burn_Tree` with multi-scale burn front noise, fine charcoal grain, and crisp 1px glowing ember fissures alongside up to `6` silhouette-anchored crown flames (`Tree_Flames`) and sub-pixel rising ember sparks.
- **Behind-generator and ground FX depth occlusion**: writes depth for descending drop-pod hulls and anchors contrails, bow shocks, touchdown flashes, `Harvester_Scoop` intake FX, `Tiberium_Cell`/`Tiberium_Spark`, EMP sparkles, and vein attack rings to `Ground_Depth` / behind-hull depth so units, harvesters, and pods occlude them cleanly.

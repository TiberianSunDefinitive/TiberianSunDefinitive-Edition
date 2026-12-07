---
title: Animated shell backdrop grid, Firestorm Mutated terrain check, and map-load speedups
category: fix
release: 26.12.7
targets:
  - type: system
    id: v2-shell
    effect: changed
  - type: system
    id: ion-storms
    effect: changed
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: map-generation
    effect: changed
  - type: key
    id: Biome
    effect: changed
---

Animates the Definitive shell grid, corrects Mutated atmosphere detection, and accelerates map loading with zero feature loss:

- **Scrolling shell backdrop grid**: scrolls the 2:1 isometric shell diamond grid smoothly (`ShellGrid::Wrap_Scroll`) with edge vignette attenuation (`ShellGrid::Vignette`) and a continuous menu redraw clock (`shelldraw.h`, `shelldraw.cpp`, `shellmenu.cpp`, `shellscreen.cpp`).
- **Firestorm-only Mutated environment**: derives `ENV_MUTATED` strictly from Firestorm's `Mutated` terrain option (`BIOME_MUTATED`: `[RandomMap] Biome=4` or its four Firestorm terrain sets — crystal/crystal cliffs, swamp, blue mold, and `FONA*` alien flora — at `>= 5` per-mille with at least one mutated Firestorm ground cell, and never from vanilla Tiberian Sun veins or veinholes; `mutatedmap.h`, `ion.cpp`). `MapGeneratorClass::Init_Map` now writes `[RandomMap] Biome=` onto generated maps.
- **Fast map and theater loading**: adds 16 KiB buffered INI line reading and `INIClass::Copy_From` / `Merge_From` (`ini.cpp`), caches overlay INIs (`ARTFS`, `LANGFS`, `YRPARITY`, `TSPIKE`, `HTOL`) across scenario loads (`rules.cpp`), caches decoded `LATGEN` transition masks and synthesized tiles (`latgensets.cpp`), and adds a single-pass loose tile index plus `IsoMixStreamCache` (`isotype.cpp`).

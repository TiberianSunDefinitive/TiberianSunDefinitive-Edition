---
title: Separate ion and storm lightning styles with translucent ionized green halo
category: fix
release: 26.12.9
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: ion-storms
    effect: changed
---

Ion storm lightning and non-damaging thunderstorm strikes use separate shader FX styles (`FX_ION_LIGHTNING` and `FX_LIGHTNING`, routed through `GPU_CFX_LIGHTNING` in `gpusprite.cpp`, `shaderfx.cpp`, `fs_gpusprite.sc`, and `fs_cfx.sc`). Ion strikes carry peak intensity and a wide translucent green halo and ground strike glow (`ion.cpp`), while non-damaging storm strikes render in cooler blue-white tones. `Viewdiag` adds benchmark helpers (`IonStrike<n>` and `HarmlessStrike<n>`) for inspection.

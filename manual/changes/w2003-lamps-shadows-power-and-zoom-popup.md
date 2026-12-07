---
title: GALITE warm-white calibration, voxel shadow/roof fixes, civilian night-power exceptions, and zoom popup backdrop
category: fix
release: 26.12.9
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: power
    effect: changed
  - type: system
    id: building-animations
    effect: changed
---

Fixes lightpost color calibration, shadow-caster ghosting, civilian/radar low-power states, and zoomed modal menu backdrops (`tactical.cpp`, `fs_worldlight.sc`, `lamppost.h`, `gpusprite.cpp`, `building.cpp`, `buildinganimlogic.h`, `anim.cpp`, `blight.cpp`, `conquer.cpp`, `video.cpp`, `shellscreen.cpp`):

- **`GALITE` warm-white calibration and roof shadow fixes**: matches `LampPost::Is_Colorable_Post` and `GALITE` lookups by `Class->IniName`, folds `LightIntensity` into warm-white RGB tints (`rr/rg/rb`) for panel pools and flares, replaces `Panel_Tint` division halos with crevice-aware highlight rolloff, and applies plain-decode owner building factors and `self_skip` so roofs (`NAWEAP`, etc.) do not step or self-shadow along box boundaries.
- **Snow voxel caster-ghosting fix**: skips duplicate 2D sprite-outline casters (`_CastPrims`) on GPU voxel records (`rec.GpuVoxJob < 0`) and restricts `ObjLit` marking to opaque records (`BLEND_OPAQUE`).
- **Civilian/neutral night-power exceptions and radar/spotlight tracking**: keeps neutral, civilian, and `MultiplayPassive` buildings plus passive non-powered structures (`BuildingAnimLogic::Lights_Dark`) lit during brownouts, while maintaining transient `AnimClass::BuildingOwner` across save/load and adding `GPU_FX_FRAME_BLEND` dark-lamp support so `GARADR_A` radar dishes and `GASPOT` spotlights darken/halt accurately under low power.
- **Duplicate zoom popup backdrop fix**: adds `Video_Set_Zoom_Popup` (`ZoomPopupGuard` in `Ingame_Menu_Dialog`) and `ScenarioActive && GameActive` backdrop guards so modal menus opened while zoomed keep a single frozen battlefield backdrop.

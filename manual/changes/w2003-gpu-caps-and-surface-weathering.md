---
title: GPU/FX cap increases and MATP snow/wetness weathering on structures, bibs, animations, walls, and bridges
category: feature
release: 26.12.9
targets:
  - type: system
    id: gpu-world-view
    effect: changed
---

Raises GPU rendering/FX capacities for dense late-game scenes and extends `.MATP` surface snow accumulation and rain wetness across world structures and bridges (`weathermath.h`, `bgfxbackend.cpp`, `gpusprite.cpp`, `gpulight.cpp`, `fs_gpusprite.sc`, `tactical.cpp`, `building.cpp`, `anim.cpp`, `cell.cpp`):

- **GPU, light, and FX buffer cap increases**: doubles transient frame buffers (`TRANSIENT_VERTEX_BUFFER_BYTES` `64 -> 128 MiB`, `TRANSIENT_INDEX_BUFFER_BYTES` `16 -> 32 MiB`), `CombatFX::POOL_MAX` (`2560 -> 5120`), `GPU_CFX_MAX_QUADS` (`48000 -> 96000`), `DMG_TAG_MAX` (`32768 -> 65536`), `FX_TAG_MAX` (`8192 -> 16384`), and `HoverRocket`/`BallisticShell::MAX_TRAILS` (`128 -> 384`), raises `MAX_SPRITES` (`65532 -> 98304`), and chunks GPU light tiles into `16,000`-tile batches (`GpuLight_Tile_Batch_Count` in `gpulight.h`/`gpulight.cpp`) so large frames never drop lighting.
- **Structure, bib, building-anim, wall, and bridge weathering**: introduces `WeatheringScope`, `WeatherMath::Pack_Rows`/`Pack_Tag`, and updated `LOOSE.MATP` (`191` entries) so structures on `TileSurface`, `BibShape` aprons (`flat_pad`), uncloaked opaque building animations (including `GPU_FX_FRAME_BLEND` dishes and glass domes), walls, and low/high bridge decks accumulate snow and rain sheen modulated by `.MATP` normals and ambient occlusion, while `UnderDoorAnim`, fire/smoke/translucent animations, and HUD overlays are excluded.
- **Thermal melting and drying**: `WeatherMath::Compute_Building_Heat` (`Gpu_Building_Heat`) emits strong heat (`0.65–1.0`) on red-health or burning structures and gentle roof warmth (`0.22–0.35`) on powered power plants, refineries, factories, radar, and tech buildings to melt snow and dry wetness while keeping baked emissives and dome glass clear.

---
title: Lightpost cutout removal, steep-slope lighting smoothing, buildup-less structure selling, and audio pack sync
category: fix
release: 26.12.7
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: key
    id: Buildup
    effect: changed
---

Fixes lightpost illumination, ramp/slope shadow banding, buildup-less post selling, and Definitive audio/INI pack sync:

- **Lightpost (`GALITE`) panel lighting**: removes binary `bvals_l.w` body cutouts on `GPU_LIGHT_PANEL` downlights in `fs_worldlight.sc`, restricts `OwnRadius` darkening (`LampPost::PANEL_OWN_RADIUS = 96.0f`) to the post's own pole/head sprite centered behind its overhanging arms with expanded shadow clearance (`LampPost::Panel_Clear_Radius`), and rolls off highlight gain on bright roofs (`mat_id > 1.5`) in `Panel_Tint` without neighbor-halo artifacts.
- **Slope lighting and shadow smoothing**: replaces stepped per-cell ground lookups on continuous 1-level slopes with bilinear `Ground_Height` interpolation and continuous `smooth_p` ray evaluation (`FACE_DEPTH = 36.0`) plus endpoint bare-ground slope bias in `Shadow_Map`.
- **Selling buildup-less structures**: adds `SellLogic::Can_Sell_Without_Buildup` and `Uses_Instant_Deconstruction` so player-buildable (`TechLevel != -1`), selectable, significant, non-wall/non-gate/non-fence/non-plug structures lacking `Buildup=` artwork (such as `GALITE`) can be sold with instant deconstruction and `RefundPercent` return.
- **Audio & INI pack sync**: syncs updated `EXPAND99.MIX` INIs (`SPATIAL.INI` with `JUGGER1@Jugg90mm=0.85,jugger2` and `FIREHAWK`, `CHATTER.INI`, `HTOL.INI`, and `BUILDSEL.INI` quiet lightpost/lighttower select sounds `GALITE=rmtnelec4:0.12` and `GASPOT=metal_thunk_01:0.16`).

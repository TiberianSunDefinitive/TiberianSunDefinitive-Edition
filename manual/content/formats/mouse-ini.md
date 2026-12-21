---
format_id: mouse-ini
title: MOUSE.INI
summary: Defines named mouse cursor frame ranges, small variants, animation rates and hotspots.
kind: file
filenames:
  - MOUSE.INI
source_files:
  - code/mouse.cpp
  - code/init.cpp
  - code/wincursor.cpp
---

The optional `[MouseTypes]` section overrides stock cursor definitions or adds custom named cursors for use in [`ACTION.INI`](/formats/action-ini/). Every stock cursor from `Normal` through `PatrolWaypoint` exists by default; omitted entries keep their built-in values.

```ini title="MOUSE.INI"
[MouseTypes]
CanMove=31,10,4,42,10,4,center,middle
CustomAim=120,4,2,-1,0,0,center,middle
```

Each entry holds eight comma-separated fields: `<StartFrame>,<FrameCount>,<FrameRate>,<SmallFrame>,<SmallFrameCount>,<SmallFrameRate>,<HotspotX>,<HotspotY>`.

- `StartFrame` must be non-negative, `FrameCount` must be at least `1`, and `FrameRate` and `SmallFrameRate` must be non-negative.
- `SmallFrame` is `-1` or a non-negative start frame. Setting `SmallFrame=-1` or `SmallFrameCount=0` disables the small radar variant and uses the normal frame range and rate.
- A configured small cursor animates using `SmallFrameCount` and `SmallFrameRate`.
- `HotspotX` accepts `left`/`min`, `center`/`middle`, `right`/`max`, or a signed pixel offset. `HotspotY` accepts `top`/`min`, `middle`/`center`, `bottom`/`max`, or a signed pixel offset. Pixel offsets clamp to `[-width, width]` and `[-height, height]`.
- Frame indices are clamped against `MOUSE.SHP` frame count; a missing shape set or an out-of-range start frame never draws outside the image.
- Untouched stock cursors retain `VectorCursor` rendering. Customized stock entries and custom cursor IDs render their configured `MOUSE.SHP` frames directly.

The file is loaded at startup and reloaded whenever a side's archives are mounted in `Prep_For_Side`, ahead of `ACTION.INI`.

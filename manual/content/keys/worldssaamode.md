---
key: WorldSsaaMode
summary: Selects world render-target supersampling in the GPU world view.
see_also: [AntiAliasMode, AnisoMode, Sharpen3D]
when_omitted:
  kind: value
  value: "Auto"
---

Local `[Video]` presentation setting in `SUN.INI` accepting `Auto`, `1x`, or `2x`. Controls supersampling of the world render target (subject to the pixel-count safety cap) without affecting simulation state.

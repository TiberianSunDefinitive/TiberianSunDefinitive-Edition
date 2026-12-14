---
title: HDR10 output on HDR displays
category: feature
release: 26.12.13
targets:
- type: key
  id: HdrOutput
  effect: added
- type: key
  id: HdrPaperWhite
  effect: added
- type: key
  id: HdrPeakBrightness
  effect: added
---

On Direct3D 11 and 12 the game now sends HDR10 (10-bit, ST 2084 / BT.2020) while Windows runs its display in HDR mode. The whole picture, battlefield, interface and menus, keeps its SDR look and is shown at paper white. Switching back to the 8-bit SDR output when Windows HDR is turned off, the window moves to an SDR display, or the option is changed in a match is meant to happen without a restart; it has not yet been checked on a real display.

Options, Video, page 2, group High Dynamic Range: `[Video] HdrOutput=` in `SUN.INI` is `0` Auto (default, follows the display), `1` On or `2` Off. `HdrPaperWhite=` sets the brightness of white in nits (`0`, the default, takes Windows' SDR content brightness). `HdrPeakBrightness=` is `0` by default, the display's reported peak: every bright battlefield pixel (sRGB 225 or more: snow, pale concrete, bright glows) rises smoothly up to that level (on a display that reports 465 nits, a bright snow field reaches about 465 nits). A number sets the peak in nits; `-1` (Off) raises nothing and keeps the SDR look. The interface is never raised. A lightning flash (a storm's flash, the sky flash of an atmosphere event) shows as it does in SDR, at paper white: a pixel under the flash is lifted no more than it was lifted just before the flash, and no more than the normal expansion would lift it. While the expansion is on, the flash is drawn over the Tiberium haze and the glows instead of under them. A `SUN.INI` that already holds `HdrPeakBrightness` keeps its value. Screenshots, save thumbnails and the end-of-skirmish still stay SDR. With HDR off, or on Vulkan and OpenGL, the picture is exactly as before.

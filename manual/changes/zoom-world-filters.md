---
title: Experimental filters and sharpening for the zoomed battlefield
category: feature
release: 26.12.14
targets:
- type: key
  id: WorldScaler
  effect: added
- type: key
  id: WorldSharpen
  effect: added
---

The Developer options page (shown with `[Debug] Developer=yes`) has a second page with two rows for
the camera zoom; they act only in Developer mode, and the Video page's **Scale filter** keeps its
default, Pixel art. **> Experimental** (`[Developer] WorldScaler`, default `None`) picks a filter for the magnified battlefield: Off keeps
today's picture (whole zooms point sampled, sharp bilinear between); **Pixel AA** weights each
texel by the share of the screen pixel it covers, blends the one edge pixel in linear light, and
samples from an origin snapped to whole screen pixels so the picture no longer crawls while it
scrolls at a fractional zoom. At 2x, 3x and 4x Pixel AA draws the same pixels as Off.
The same row holds the scalers of the owner's test run, each with a hover text: **Catmull-Rom**
and **Lanczos2** (smooth 4x4 kernels), the same two on **voxel vehicles only** (the rest of the
battlefield as Off), **xBR-lv2**, **xBR-lv2 no-blend**, **xBR + anti-dither** (a dither blend
written for this engine, then xBR with hard edges; the gdapt pre-pass was left out because its
source states no licence), **xBRZ** (freescale), **HQ2x** and **HQ4x** (pattern scalers, exact
only at a whole zoom that is a multiple of their factor). Every experimental filter samples from
an origin snapped to whole screen pixels, so none of them crawls while scrolling.
**Zoom sharpening** (`[Developer] WorldSharpen`, 0 to 100 percent, default 0, off) sharpens each
battlefield texel with contrast-adaptive sharpening before it is magnified, so at a whole zoom
every texel stays one flat block. It goes with Off, Pixel AA and the two kernels; the edge and
pattern scalers draw without it.

Both act only while the zoom magnifies the battlefield. Health bars, brackets, text, order lines
and the screen interface keep today's pixels: the filters leave every pixel that touches them
alone. With both rows off, or with Developer mode off, nothing changes and nothing extra is drawn.
A demo pane beside the **> Experimental** row always shows the chosen filter on a fixed piece of
a game capture at 2x zoom (a vehicle and its ground) next to the same piece with the filter off;
with None chosen it shows the piece without a filter. The demo pictures (`Shell\ZOOMDEMO_<name>.PNG`) were cut from game
captures made with each filter on, so they show the shaders' own output.

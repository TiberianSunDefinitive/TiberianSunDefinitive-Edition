---
key: ScaleMode
summary: How the picture is filtered when the window is larger than the resolution the game renders at.
when_omitted:
  kind: value
  value: PixelArt
---

The game renders at [`ScreenWidth`](/keys/screenwidth/) by [`ScreenHeight`](/keys/screenheight/) and that picture is scaled into the window. This setting chooses how it is filtered on the way, and accepts three names, in any capitalization:

| Value | Result |
| --- | --- |
| `PixelArt` | Sharp pixels whenever the window is larger than the picture |
| `Nearest` | Plain pixel doubling, at the cost of uneven pixel sizes |
| `Linear` | Smooth, at the cost of blurring the artwork |

`PixelArt` is a compromise between the other two. At an exact multiple — a 640-wide picture in a 1280-wide space — it does what `Nearest` does, because whole pixels already land on whole pixels. At any other size above the picture it magnifies to the next whole multiple with hard edges and then shrinks that smoothly into the window, which keeps the artwork sharp without the uneven pixel sizes that `Nearest` alone produces at fractional scales.

The size only matters to `PixelArt`. A window smaller than the rendering resolution has no whole multiples to preserve, so it falls back to the smooth filtering that `Linear` uses at every size; `Nearest` samples the same way whether the picture is being enlarged or reduced.

A name the game does not recognize leaves the setting at the value it already had, which is `PixelArt` unless a previous save wrote something else.

[`ScreenWidth`](/keys/screenwidth/) and [`ScreenHeight`](/keys/screenheight/) choose how much map the tactical view shows, not how sharp the tiles are. Iso cells stay 48 by 24 pixels. A 3840-wide picture is a wide field of view with small units. A 1920 by 1080 picture in a 4K window with `PixelArt` and [`IntegerScaling=yes`](/keys/integerscaling/) is the readable preset: fewer cells on screen, units twice as large, and a quarter of the raster work.

The display options screen lists the three names and writes the choice back to `sun.ini`.

Set [`IntegerScaling`](/keys/integerscaling/) to confine the picture to whole multiples instead of filling the window.

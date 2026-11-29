# Phase 1 render design notes (2026-11-07)

Review of byte-identical render optimisations. Nothing below is applied until the benchmark
harness confirms identical frame checksums and a measured gain.

| Id | Change | Verdict | Est. saving at 4K | Risk |
| --- | --- | --- | --- | --- |
| A | Delete the PAN-pass DepthBuffer/AlphaBuffer fill (`tactical.cpp` ~1361); the BACKGROUND fill (~1436) always runs on the same frames | Accept | 3-5 ms | Very low |
| C | `Backend_Update_Rect`: `bgfx::makeRef` instead of `bgfx::copy` for the 565 path when a `frame()` follows; keep `copy` when minimised and on the BGRA8 `_ConvertBuffer` path | Accept | 2-4 ms | Low; confirm single-threaded `frame()` runs `renderFrame()` inline |
| E | `isotype.cpp` ~2360: whole-row fast path when the row's alpha run does not cross the ring boundary | Accept | 0.5-2 ms | Low; check `PixelTranslate`/`LightRemap` types |
| B | Draw tiles straight into the composite on full redraws | Conditional | 2-3 ms | Medium; foot.cpp:3812, partsys.cpp:1289/1418, ion.cpp:178 and scroll.cpp:406 reference `CompositeSurface` |
| D | Limit the TBLACK fill to map margins | Reject | - | Edge-tile gaps inside the view rely on it |

Proof for A: `fullredraw` in BACKGROUND is a superset of PAN's (same `redraw` parameter;
every PAN branch that sets `fullredraw` also sets the static `scrolled_off_screen`, and
BACKGROUND then forces `fullredraw`). Fills are idempotent and nothing between them touches
the buffers.

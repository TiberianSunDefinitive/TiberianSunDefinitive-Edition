# HDR10 output

Owner item 21 (wave 2100, lane hdr-2115), extended with Vulkan HDR10 in lane recouple-6200. Code: `code/bgfxbackend.cpp`
(Hdr_Update, Submit_Hdr10_Encode, Hdr_Take_Screenshot, Hdr_Probe), `code/hdrencode.h` (settings and maths, tested by
`tests/hdrencode`), `code/renderchoice.h` (`Hdr_Renderer_Eligible`, `Sanitize_Hdr_Metadata`, and `HdrProbeWatchdog`, tested by `tests/vkhdr`),
`code/hdrdisplay.cpp` (display query), `code/shaders/fs_present_hdr10.sc`, the bgfx Direct3D 12 and Vulkan patches in
`thirdparty/CMakeLists.txt`, rows on Options, Video, page 1.

## Settings (`SUN.INI` `[Video]`)

| Key | Values | Default |
|---|---|---|
| `HdrOutput` | 0 Auto (HDR10 while Windows runs the window's display in HDR), 1 On, 2 Off | 0 |
| `HdrPaperWhite` | nits for SDR white, 80 to 1000; 0 = Windows' SDR content brightness (200 when Windows reports none) | 0 |
| `HdrPeakBrightness` | -1 = nothing raised; 0 = raise bright world pixels up to the display's reported peak (1000 when none); else nits | 0 |

`[Debug] HdrProbeDump=yes` (evidence tooling, off by default) turns on the back-buffer probe: once about 120 presents
after a switch to HDR10, and in the frame of every screenshot. Each probe is logged and written to `HDRPROBE_<n>.BIN`;
each HDR10 screenshot also writes the SDR frame's alpha (the interface coverage the encode reads) to `HDRMASK_<n>.BIN`
in the user folder. Without the key no probe runs (a capture costs a GPU sync and a pass over the buffer).

HDR10 is offered on Direct3D 11, Direct3D 12, and Vulkan (when bgfx reports `BGFX_CAPS_HDR10` and `RGB10A2` back-buffer
support via `RenderChoice::Hdr_Renderer_Eligible`). OpenGL has no colour-space control.

## How it works

- On Direct3D 11 and 12, bgfx picks the swap-chain colour space from the back-buffer format alone (`Dxgi::updateHdr10`,
  `src/dxgi.cpp`): `R10G10B10A2_UNORM` gets `RGB_FULL_G2084_NONE_P2020`, BGRA8 gets `RGB_FULL_G22_NONE_P709`, and it
  sets HDR10 metadata from the containing output.
- On Vulkan, `thirdparty/CMakeLists.txt` patches `renderer_vk.h` and `renderer_vk.cpp` so bgfx enables
  `VK_EXT_swapchain_colorspace` and `VK_EXT_hdr_metadata` when supported, sets `BGFX_CAPS_HDR10`, picks
  `VK_FORMAT_A2B10G10R10_UNORM_PACK32` with `VK_COLOR_SPACE_HDR10_ST2084_EXT` when `BGFX_RESET_HDR10` is set (or
  `VK_COLOR_SPACE_SRGB_NONLINEAR_KHR` otherwise), and applies `vkSetHdrMetadataEXT` with ST 2086 BT.2020 primaries and
  0.001 nit minimum luminance. `Hdr_Update` passes live `DisplayPeak`/`_HdrPeak`/`FullFrameNits` (sanitized via
  `RenderChoice::Sanitize_Hdr_Metadata`, defaulting to 1000 / `maxLuminance` / 400 nits when unavailable) through
  `opents_vk_set_hdr_metadata` into `vkSetHdrMetadataEXT` before swapchain creation and on live updates.
- `Hdr_Update`, `Backend_Set_VSync`, and `Backend_On_Resize` pass `BGFX_RESET_HDR10` with `TextureFormat::RGB10A2`
  while HDR10 is active (and clear `BGFX_RESET_HDR10` with `BGRA8` on fallback or SDR), so VSync switches and window
  resizes preserve the 10-bit HDR10 swap chain.
- Back-buffer probe timeout: `RenderChoice::HdrProbeWatchdog` guards `_HdrProbeQueued` with a 16-frame timeout
  (`DEFAULT_TIMEOUT_FRAMES`), clearing the guard if the `hdr-probe` read-back callback does not arrive so an unreadable
  swap chain cannot stall `Hdr_Update`.
- bgfx's Direct3D 12 renderer builds back-buffer pipelines for `R8G8B8A8_UNORM` and leaves the format out of the
  pipeline hash. `thirdparty/CMakeLists.txt` builds a patched copy of `renderer_d3d12.cpp` (the submodule is not
  touched): back-buffer pipelines use the HDR format and hash it, and a format change drops the last-pipeline
  shortcut. With the 8-bit back buffer the pipeline descriptions and hashes are unchanged. Configure fails if
  the patch no longer applies after a bgfx update.
- The display under the window is read about once a second (`MonitorFromWindow` against DXGI outputs; colour
  space, MaxLuminance, MaxFullFrameLuminance; Windows' SDR white level from `DisplayConfigGetDeviceInfo`). Turning
  Windows HDR on or off, or moving the window to another display, is followed without a restart. With
  `HdrOutput=2` the display is read once for the log only.
- With HDR10 active the present pass draws exactly as before, into an 8-bit window-sized target. One extra pass
  (view 27, `fs_present_hdr10.sc`) encodes it texel for pixel into the back buffer: sRGB decode, white at paper
  white, BT.709 to BT.2020, ST 2084 (PQ). The interface therefore keeps its SDR look at paper white.
- Highlight expansion, on by default (`HdrPeakBrightness=0`, the display's peak; the owner chose "On" on 2026-12-10,
  lane hdr2-2225; before that it was off). A `SUN.INI` that already holds the key keeps its value; `-1` turns it off.
  In HDR10 mode only, the scene target's alpha marks the world (alpha 0 over the world pieces at the start of
  the interface step; every interface layer drawn after it writes its coverage). The encode raises the world part
  of a pixel whose brightest linear channel is above 0.75 (sRGB 225 or more) smoothly towards the peak (white
  reaches the peak). That is any bright world pixel, not only emissive ones: on the owner's snow map 16.8 % of
  pixels pass the knee and the pale snow field rises to the peak; lit concrete is raised too. Alpha 1 (interface,
  menus, letterbox, the CPU view) is never raised.
- Lightning flashes with the expansion on (lane hdr2-2225): the storm's flash (a `dst * (1 + gain)` quad, with the
  strike-centred ellipse of a bolt) and the sky flash of an atmosphere event (additive quads that ion.cpp marks with
  `GPU_WEATHER_SKY_FLASH_MARK`) multiply or add to 8-bit values, so without help every pixel a flash pushes past
  sRGB 225 would rise to the peak: on a bright snow view a flash that is a brief white sheet in SDR became a sheet at
  the display's peak (measured on 53331650 with the peak forced on: forced sky flash on icecliff at noon, 0.1 % ->
  5.5 % of the frame above paper white, 1.8 % above 400 nits; the owner's snow screenshot with a bolt's flash applied
  offline, 70 % above 400 nits). Now gpupost holds those quads back (`GpuPost_Set_Flash_Deferred`) and the backend
  draws them in `VIEW_WORLD_DIM`, after the haze and the glows and before `VIEW_POST_OVERLAYS` (whose light resolve
  copies the scene at its start and would draw over a flash put on later), after a blit of the scene
  (`_HdrPreFlash`, frame-sized BGRA8, 31.6 MB at 3840x2160, made when HDR10 with raised highlights becomes active so
  that no allocation falls in the middle of a match; the blit runs only on presents with a flash). The
  encode reads that copy through a window-to-scene map (present rectangle and camera zoom) and lifts each pixel by
  the lesser of the ratio it had before the flash and the ratio it has now, never above the peak
  (`HdrEncode::Expand_Flashed`): what the flash brightens is shown as in SDR, at paper white, a pixel already lifted
  keeps its lift, and a pixel darkened after the copy (the soft shroud, the dim quad) gets no more than the plain
  expansion. The lift is written as `m + m * world * (peak/paper - 1) * t^2 / m_before`, which is exactly `m` where
  `world == 0`: a ratio `m_before / m_before` is not exactly 1 on the GPU and moved 45 radar pixels by one PQ code on
  an earlier build, so interface pixels now take the same code under a flash as without one. Order change in this mode only: the flashes are drawn over the Tiberium haze and the glows instead of
  under them (measured on the head: at most 3 sRGB levels in 0.01 % of the frame for the sky flash, at most 4 levels
  in 0.06 % for a storm bolt, 1-2 levels elsewhere; the bolt's ellipse is drawn), and the sky flash is scaled by the world's dimming
  instead of going under the dim quad. Without the expansion, or in SDR, nothing changes. The ambient lift a storm
  flash gives the world's lighting (`LightSourceClass::LightningFlash`), the ion glow at the strike and the sea flash
  are drawn before the copy and are not undone. A forced storm bolt on icecliff (`IonStrike0=150:150:300`, Type=IonStorm,
  noon) raised at most 0.20 % of the frame above paper white and 0.06 % above 400 nits in its worst probe (the same
  in 53331650: the frame before the flash quad lands), and 0.14 % / 0.008 % in the flash frames (0.53 % / 0.21 % in
  53331650 with the peak on). The blizzard whiteout veil (`bgfxbackend.cpp`) is a near-white sheet drawn before the
  marking and is not a flash; it was not measured. Explosion, EMP and other weapon flashes are local lights drawn after the
  mask and are raised as world highlights; the engine has no full-screen nuclear or EMP flash, and its fades only
  darken.
  Runtime (D3D12, 3840x2160, HDR10 display reporting a 500-nit peak, the head of hdr2-2225 against 53331650 with the
  peak forced on, forced sky flash on icecliff at noon): 1x 5.98 % -> 1.19 % of the frame above paper white, 2.09 % ->
  0.15 % above 400 nits, 1.68 % -> 0.04 % above 440; 1.5x zoom 6.90 % -> 1.77 %, 3.36 % -> 0.26 %; 2x zoom 7.58 % ->
  2.66 %, 4.55 % -> 0.49 %. Interface pixels (alpha 1) carry exactly the PQ codes of 53331650 in the flash frames,
  outside the HUD clock (0 of 1.32 million differ), and never pass paper white. `[Debug] HdrFlashShowCopy=yes`
  (evidence tooling) makes the encode show the pre-flash copy where the map reads it: at 1x, 1.5x and 2x the copy's
  edges line up with the frame's shot at offset 0,0 in each of nine tiles, so the map reads the right texel under
  the zoom. An earlier build that drew the flashes in the interface step lost the bolt's ground ellipse under the
  light resolve (pictures `shots-fixes-2200/hdr2-2225/build1_*.png`).
- Camera zoom with the expansion on: at a whole factor the world mask is magnified with the scene (point
  sampled) and the lifted screen interface writes its coverage (alpha 1) over it; at a fractional factor the sharp
  program writes alpha 1, so the mask is drawn again point sampled, alpha only. Dialog rectangles put back from the
  frame (alpha 1) and the held pop-up backdrop keep their alpha. The same happens for the pixel-art sharp present.
  So the same world pixels are raised at every zoom and the interface never is.
- Screenshots in HDR10 mode are read back from the 8-bit target, so they hold what the SDR back buffer would have
  held. Save thumbnails are drawn on the CPU and never touch the back buffer. The engine has no video recorder.
- HDR off or unavailable: BGRA8 back buffer, no extra target, pass or alpha marking; the frame is as before.
- HDR10 is only switched on when the encode program exists and the SDR target can be made. If the encode pass
  cannot run in a present (for example the target fails after a resize), the back buffer goes back to BGRA8 before
  anything is drawn, screenshot requests still waiting are taken from the 8-bit back buffer in order, and HDR10 is
  tried again when a setting, the window size or the renderer changes.
- The end-of-skirmish still (`LASTGAME.JPG`): `Backend_Wait_Screenshots` runs the encode pass alone over the
  frame already shown (the same picture) until the SDR read-back has landed, since the waiting API thread makes
  no presents.
- Cost: the encode is one full-window pass (view 27); the present pass draws into the SDR target instead of the
  back buffer at the same cost. The SDR target is width x height x 4 bytes (3840x2160: 31.6 MB); with the expansion
  on, the first lightning flash adds the pre-flash copy (the same size) and each present with a flash one blit of the
  scene into it (not measured: the lane's game runs stopped before its performance runs); a screenshot
  adds a read-back texture of the same size while it is taken. A benchmark run logs the encode pass's GPU time
  once per switch (`HDR: encode pass (view 27) GPU time ...`).
- Discord overlay: the hooked overlay draws into the swap chain, which is R10G10B10A2 with ST 2084 in HDR10 mode.
  Not tested. If it looks wrong, `HdrOutput=2` restores the 8-bit swap chain.
- Not tested at runtime: following a live Windows HDR toggle, a move to another monitor, or the options row in a
  match (the test harness cannot change the owner's display).

## Log lines

- `HDR: display \\.\DISPLAYn colour space ..., peak ... nits, full frame ... nits, SDR white ... nits`
- `HDR: output HDR10 (setting ...): swap chain R10G10B10A2_UNORM, colour space RGB_FULL_G2084_NONE_P2020 ...`
  (or `VK_FORMAT_A2B10G10R10_UNORM_PACK32, colour space VK_COLOR_SPACE_HDR10_ST2084_EXT` on Vulkan) or
  `HDR: output SDR (...): swap chain B8G8R8A8_UNORM, colour space RGB_FULL_G22_NONE_P709`
  (or `VK_FORMAT_B8G8R8A8_UNORM, colour space VK_COLOR_SPACE_SRGB_NONLINEAR_KHR` on Vulkan)
- `HDR: updated Vulkan HDR10 metadata (max N nits, maxCLL N nits, maxFALL N nits)` when live metadata changes on Vulkan.
- `HDR: back-buffer probe N: format RGB10A2 ...` with `[Debug] HdrProbeDump=yes` only: a read-back of the real
  swap-chain buffer with its format, the centre pixel and the brightest pixel in nits.
- `HDR: back-buffer probe timed out after 16 frames; releasing probe guard` if a probe does not complete within 16 presents.
- `HDR: the HDR10 encode pass cannot run ...; output back to SDR ...` on a fall-back.
- `HDR: encode pass (view 27) GPU time over N frames ...` once per switch when the view profiler runs.

The colour space in the output line is the one bgfx sets for that format; DXGI has no call that reads it back.

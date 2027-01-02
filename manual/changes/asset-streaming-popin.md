---
title: Zero-pop-in 3D asset streaming, D3D12 tiled mip streaming, persistent SignSheet cache, and viewport culling fixes
category: performance
release: 26.12.21
targets: []
---

3D asset streaming, Direct3D 12 texture residency, base terrain tile streaming, and viewport culling
have been overhauled to eliminate mid-match asset pop-in, texture upload hitches, and viewport-edge
disappearances across 8 GB to 24 GB GPUs:

- **Direct3D 12 tiled/reserved texture streaming and async copy:** Large 3D mesh and sign-sheet
  textures use Direct3D 12 reserved/tiled resources backed by uniform 64 KB tile pools with
  always-resident low-mip tails, hardware `ResourceMinLODClamp` smooth mip ramps, 4 KB placed heaps
  for small textures, a dedicated Direct3D 12 `COPY` queue for asynchronous mip uploads, and a
  unified `MemStats::Effective_Card_Budget` VRAM guardrail across all allocators.
- **Progressive 3D mesh streaming and split-stream `TSM4`:** `TSM4` splits mesh geometry and
  always-resident low-mip tails from higher mip levels so newly visible 3D units, vehicles,
  bridges, trees, and structures render immediately in 3D on frame 1 without falling back to 2D
  stand-ins or disappearing, while higher mips stream in smoothly and demote under VRAM pressure
  without destroying handles.
- **Base terrain streaming (`HDP5` / `GpuTerrain`):** Terrain atlases retain an always-resident
  coarse mip layer and stream full-resolution tiles asynchronously using velocity-biased look-ahead
  and unzoomed 1x camera envelopes so rapid pans, camera jumps, and zoom-outs never expose missing
  terrain or reload storms.
- **Persistent `.BCS` SignSheet disk cache and 128 px tail:** Animated 3D building signs cache their
  BC7 mip chains under `Cache/SignSheets/` with a standalone 128 px low-mip tail at the front of
  each record, 512 MB LRU disk cap, atomic Windows writes, wall-clock idle eviction scaled by GPU
  memory tier, and hardware mip-clamp streaming.
- **Engine-free predictive streaming scheduler (`StreamSched`):** A strictly read-only 6-band
  priority scheduler coordinates camera velocity look-ahead, unzoomed 1x view envelopes,
  `CameraEpoch` cancellation on jumps or velocity reversals, speculative VRAM admission, winter
  dual-residency pre-warming, MP starting-view preload ordering, and debounced sidebar/minimap
  hover, bookmark, Spacebar, Home, production, dropship, and superweapon intents.
- **Viewport culling and ambient fade fixes:** Conservative screen bounds prevent tall animations,
  descending drop pods, high-altitude aircraft water reflections, and off-edge 3D building dynamic
  ground lights from popping at the viewport border; ambient birds, civilian crowds, and zoomed
  grass smoothly fade across shroud, margin, and zoom transitions.
- **Pop-in telemetry (`BENCH popin`):** Frame profiling tracks view jumps, mesh stand-in stages,
  miss wait times, reloads, sign stand-ins, coarse terrain draws, D3D12 texture creates, live
  handles, and 3D invisibility counts.

The lockstep simulation, saves, replays, and network matches are unchanged. Diagnostic switches in
`[Debug]` (`D3D12TiledStreaming`, `D3D12AsyncCopy`) allow restoring committed D3D12 texture
allocation or direct-queue uploads for comparison.

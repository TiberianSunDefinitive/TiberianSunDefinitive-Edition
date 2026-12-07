---
title: D3D12 shake blit and scissor bounds, MF software video decode, and bounded device-lost recovery
category: fix
release: 26.12.7
targets:
  - type: system
    id: rendering
    effect: changed
  - type: system
    id: v2-shell
    effect: changed
---

Fixes D3D12 `DXGI_ERROR_DEVICE_REMOVED` crashes during screen shake, Media Foundation shell movie contention, and renderer recovery:

- **Safe blit and scissor clamping**: adds `gpurectclamp.h` (`Compute_Shake_Blit_Rect`, `Clamp_Scissor_Rect`, `Clamp_NonNegative_Scissor`) across `bgfxbackend.cpp`, `gpulight.cpp`, `gpupost.cpp`, `gpucfx.cpp`, and `gputerrain.cpp` so negative destruction-shake offsets or edge clips never wrap unsigned 16-bit GPU blit or scissor coordinates.
- **Media Foundation software decode and shell exit cleanup**: forces Media Foundation shell menu movie decoding onto CPU RGB32 (`MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS=FALSE`) to avoid uncoordinated DXVA/GPU decoder contexts alongside D3D12, fixes interrupted seek error flagging (`ShellVideoClass`), and pairs `Video_Stop()` with `Movie_Stop()` across menu transitions and shell exit.
- **Bounded `DeviceLost` recovery**: replaces immediate abort on `bgfx::Fatal::DeviceLost` with `DXGI`/`D3D12` `GetDeviceRemovedReason()` diagnostics and bounded reinitialization (`BgfxDeviceLostPolicy`: at most 1 rapid retry per 10 seconds and 4 recoveries total), abandons stale pending screenshots, and preserves dirty-present / skirmish end-snapshot updates across recovery.

---
title: Add built-in MP4 video clip recording (Shift+F9) with game audio and Controls UI
category: feature
release: 26.12.20
targets:
- type: command
  id: ClipRecordToggle
  effect: added
- type: system
  id: rendering
  effect: changed
- type: system
  id: audio-options
  effect: changed
- type: system
  id: v2-shell
  effect: changed
---

OpenTS now records short MP4 gameplay clips (`H.264` `yuv420p`, `AAC-LC`, `faststart`) using Windows Media Foundation with hardware acceleration first and automatic software fallback:

- **Record Video Clip (`ClipRecordToggle`, default `Shift+F9` when free, rebindable in Hotkeys)** starts and stops recording into the shared `Clips` folder with date-and-time names (`YYYY-MM-DD_HH-MM-SS.mp4`).
- Clips capture the complete picture the player sees, interface included, identically in SDR and HDR10, using a GPU packed-NV12 downscale shader (`fs_clip_nv12`) and a 3-slot non-blocking async read-back ring.
- A compact `REC 00:00` indicator appears in the top-left corner while recording and is never recorded inside the clip.
- Recording taps only OpenTS's internal stereo mixer (never a microphone or other programs), pauses cleanly across Alt+Tab or window minimize without drift, survives window resize and graphics device reset, enforces a 5-minute clip cap and 500 MB free-disk guard, and removes only its own leftover `.mp4.part` files on startup.
- Under **Options -> Controls -> CAPTURE**, players can choose **Clip quality** (`720p 30 FPS`, `1080p 30 FPS` default with a hardware encoder or `720p 30 FPS` on software-only systems, `1080p 60 FPS`), toggle **Include game audio** (on by default), and open the **Clips folder** with `OPEN FOLDER`.

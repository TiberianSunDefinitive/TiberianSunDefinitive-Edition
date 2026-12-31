---
title: Instant replay clip buffer (Shift+F10)
release: 26.12.20
category: feature
targets:
- type: command
  id: ClipSaveBuffer
  effect: added
- type: system
  id: v2-shell
  effect: changed
---

You can now optionally keep the last 15, 30, or 60 seconds of gameplay buffered in memory and save them to an MP4 clip with a single key press.

## What changed

- **Off by default (`Instant replay buffer`):** Under **Options -> Controls -> CAPTURE**, a new **Instant replay buffer** cycler lets you choose **Off** (default), **15 s**, **30 s**, or **60 s**. When **Off**, the buffer does not allocate memory, open an encoder, or read frames from the GPU.
- **Save last moments (`Shift+F10`):** When the rolling buffer is enabled, pressing `Shift+F10` (rebindable in **Hotkeys** under **Interface** as **Save Instant Replay Clip**) saves the last 15, 30, or 60 seconds into the shared `Clips` folder as a fast-start H.264/AAC MP4 (`YYYY-MM-DD_HH-MM-SS.mp4`) without re-encoding.
- **Memory and safety limits:** Compressed H.264 and AAC packets are kept in a rolling RAM ring capped at 128 MB, trimmed cleanly on 1-second IDR keyframe boundaries so every saved clip starts cleanly. Pausing on Alt+Tab/minimize, disk-space checks, and clean shutdown all work the same as live recording.

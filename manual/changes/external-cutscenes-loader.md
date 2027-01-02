---
title: External cutscenes loader and optional pack downloader
category: feature
release: 26.12.22
targets:
- type: format
  id: opents-ini
  effect: changed
---

The engine now supports loading `MOVIES*.MIX`, `cutscenes\Rerender\*.mp4`, and
`cutscenes\_Upscale\*.mp4` from an external directory without restarting or
maintaining a separate core build.

Resolution follows this order: `-MOVIEDIR <path>`, `SUN.INI` `[Movies]
ExternalPath=`, `OPENTS.INI` `[Directories] Movies=`, and read-only auto-detect
(`[Movies] AutoDetect=yes`, default `yes`). Auto-detect only runs when no local
`MOVIES*.MIX` is present and checks `%LOCALAPPDATA%\TiberianSunDefinitive\Cutscenes`,
standard Steam/EA/Origin/CnCNet/Westwood install folders, and read-only registry
entries.

`Options -> Game` and `Campaign -> Cutscenes` add status readouts and buttons
to locate a folder, auto-detect, clear the external link, or download an
optional pack from `[Movies] PackURL=` (or `-MOVIEPACKURL <url>`, default empty).
Downloads reuse `updater_core` with HTTPS enforcement, SHA-256 verification,
optional Ed25519 signature checks, atomic staging swap, and live hot-mount.

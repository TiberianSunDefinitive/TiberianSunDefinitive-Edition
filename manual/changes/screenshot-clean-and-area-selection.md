---
title: Add clean battlefield screenshots (Shift+F11) and area-selection screenshots (Ctrl+Shift+F11)
category: feature
release: 26.12.20
targets:
- type: command
  id: ScreenCaptureClean
  effect: added
- type: command
  id: ScreenCaptureArea
  effect: added
- type: system
  id: rendering
  effect: changed
- type: system
  id: v2-shell
  effect: changed
---

Two new screenshot commands join `Screen Capture` under the `Interface` category in Hotkeys, claimed only when their default keys are free so existing player bindings stay untouched:

- **Clean Screenshot (`ScreenCaptureClean`, default `Shift+F11`)** captures the live battlefield without the sidebar, health bars, unit indicators, selection outlines, tooltips, chat, or modals, reading the pre-UI scene target at 1x or zoomed view with no screen flicker.
- **Area Screenshot (`ScreenCaptureArea`, default `Ctrl+Shift+F11`)** opens a presentation-only drag box to snip a chosen rectangle from the screen without altering unit selection; `Esc`, right-click, `WM_CANCELMODE`, or focus loss cancels cleanly.

Both save timestamped full-resolution PNG files in the shared `Screenshots` folder and follow the `Copy screenshot to clipboard` option and saved/failed notices.

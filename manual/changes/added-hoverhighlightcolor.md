---
title: Added HoverHighlightColor UI control key
category: feature
release: 26.12.18
targets:
- type: key
  id: HoverHighlightColor
  effect: added
---

Adds optional `HoverHighlightColor=` in `[Ingame]` and per-side sections of `UI.INI` to color the outline drawn around usable hovered sidebar cameos and inactive category tabs while input is unlocked. Side switches clear stale colors and omitted values preserve the native white hover frame.

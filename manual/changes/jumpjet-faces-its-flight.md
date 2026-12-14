---
title: Jump jet infantry no longer fly backwards
category: fix
release: 26.12.13
targets:
- type: system
  id: infantry-animation
  effect: changed
---

A jump jet soldier in flight is drawn facing the way it flies. It used to be drawn facing any target it held, so one that had picked up a target behind it (a computer soldier does so on its way to somewhere else) flew backwards. Hovering, standing or firing, it still faces its target. Drawing only; the game state is unchanged.

---
title: Auto-save counts real time
category: feature
release: 0.2.38
targets:
- type: key
  id: AutoSaveMinutes
  effect: changed
---

In single-player games the auto-save interval is measured in minutes of real time instead of game
frames, so a faster or slower game speed no longer changes how often it saves. Time spent paused,
in a menu or with the window out of focus does not count. The save is still written at the frame
boundary, and a multiplayer auto-save keeps counting frames so every machine saves together. The
**Auto-save every** choice now reads in real minutes.

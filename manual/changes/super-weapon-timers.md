---
title: Add ShowTimer, ShowSuperTimers, and ToggleSuperTimers
category: feature
release: 26.12.18
targets:
- type: key
  id: ShowTimer
  effect: added
- type: key
  id: ShowSuperTimers
  effect: added
- type: command
  id: ToggleSuperTimers
  effect: added
---

Super weapon types accept `ShowTimer=` (default `yes`), `[Options]` in `SUN.INI` accepts `ShowSuperTimers=` (default `yes`), and the command registry includes `ToggleSuperTimers` with no forced default binding. The toggle acts outside campaign missions, resets per match, and the watch panel skips passive houses in multiplayer matches.

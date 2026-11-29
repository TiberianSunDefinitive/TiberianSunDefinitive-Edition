---
title: Click the HUD match timer to show the game clock
category: feature
release: 26.11.17
targets:
- type: system
  id: sidebar
  effect: changed
---

Clicking the match timer at the top of the v2 HUD swaps it between the match time (`T+00:00`, the time since the match began) and the game clock: the time of day in the game world, on a 24-hour face as `HH:MM`. A small label and picture say which one is showing: a stopwatch and MATCH, or a sun and DAY, or a moon and NIGHT. Resting the mouse on the timer shows what a click will do, and the timer lights briefly when clicked. Only the timer is a button; the local time beside it is unchanged.

The game clock follows the day and night cycle, so it runs faster at higher game speeds, stands still while the game is paused and carries on correctly from a loaded save. When a map turns the cycle off with `[Weather] DayNight=no` it shows the fixed `StartHour=`, or the hour the map's own lighting suggests. Under the Classic and CnCNet rulesets there is no time of day, and it shows `--:--` labelled CLOCK.

The choice is kept on this computer in `SUN.INI` under `[Accessibility]` as `HudClock=Match` or `HudClock=GameClock`, apart from the gameplay options, and is also a row (Clock readout) on the Interface page of the options screen. It is the same for observers and when watching a replay, and it never reaches a save or the network. Mission timers are separate and unchanged.

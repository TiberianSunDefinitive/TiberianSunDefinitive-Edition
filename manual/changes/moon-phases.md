---
title: Give the night a moon that waxes and wanes
category: feature
release: 26.12.2
targets:
- type: system
  id: ion-storms
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

In the GPU world view the day and night cycle now has a moon that goes through eight phases, one each night: new, waxing crescent, first quarter, waxing gibbous, full, waning gibbous, last quarter and waning crescent. A full moon night is brighter and more silver than the nights were before, with firmer moonlit shading on buildings and units; a new moon night is darker and bluer, lit mostly by lamps, headlights and fires. The quarters look much as every night did before. The phase changes at noon, so it never jumps in the dark, and each match starts on a phase of its own.

The game clock on the HUD shows the moon in tonight's phase at night, and resting the mouse on the clock names the phase. In the picture it changes only what is drawn: the light the game keeps for each cell is as before. The moon also changes the night accuracy penalty (see "Let the moon change how well units aim at night"). Maps without the day and night cycle (`[Weather] DayNight=no`) are unchanged.

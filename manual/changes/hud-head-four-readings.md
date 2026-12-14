---
title: The HUD head shows match time, game clock, weather and local time together
category: feature
release: 26.12.14
targets:
- type: system
  id: sidebar
  effect: changed
---

The head of the sidebar shows four readings at once in the room the side's name used to take: the match time with
the stopwatch on the first row; the time of day in the game world with the sun or the moon, then the weather word, on
the second; the computer's clock under LOCAL on the right, behind a rule. Clicking the head no longer switches
between the match time and the game clock. Without a day and night cycle the game clock is left out, and without a
weather readout the word; the rest keeps its place. Digits sit in equal cells so nothing shifts as they tick. The
weather word shrinks first, then the game clock's digits, and a word that still does not fit (in a spectator's
shorter head) scrolls; nothing is cut. The tooltip tells the weather forecast and the moon.

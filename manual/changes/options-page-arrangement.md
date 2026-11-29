---
title: Regroup the options screen by what each setting does
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
---

The options screen, on the main menu and over a match, puts each setting on one page. Game holds Game speed, Auto-place upgrades, saving and the cheats. Video holds Display (output, filter, movies), Quality (Detail, the GPU world view and its lighting) and Shroud. Audio holds the levels, the effects mix, the voices, the music and the ambient layer. Interface holds the HUD's text and hints and what is drawn on units. Controls holds Hotkeys, Build grid keys, Click scheme and the scrolling rows. Accessibility keeps the settings made for a need. Online is unchanged.

Moved: Auto-place upgrades from Interface to Game; Scroll speed, Scroll coasting, Edge scrolling and Click scheme to Controls only (Game and Controls both showed the last three); Build grid keys from Accessibility to Controls; Health bars from Accessibility to Interface, next to Damaged unit health bars, with a button in its old place; Stretch movies to Display; Income tick into the Levels group. Click scheme, Auto-save every and the Detail, Game speed and Map border fade readouts now use the same capital letters as the other rows. The mouse wheel now moves every cycler row, as it already did on the others. No key, value or meaning in `SUN.INI` changed. While Health bars is Damaged or All visible, Damaged unit health bars shows on and greyed out, because those levels already draw its bars. A greyed-out toggle that is on, such as a cheat shown over a match, now shows its switch instead of an empty box.

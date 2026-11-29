---
title: Add cutscene captions
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
---

The ACCESSIBILITY options page has a CAPTIONS group with four rows: **Cutscene captions** (on by default, `[Accessibility] CutsceneCaptions`), **Caption size** (Small, Medium, Large, Extra large; a share of the screen height), **Caption background** (Off, 25%, 50%, 75%, Solid) and **Speaker names** (Names and colour, Names, Off).

With Cutscene captions on, a movie that has a caption file shows its text over the picture. The files are WebVTT, one per movie, in `Captions\<language>\<movie>.vtt` beside the game (for example `Captions\en\GDI01_SB.vtt`); `[Accessibility] CaptionLanguage` picks the folder, and a missing file falls back to `en`. A movie with no file shows nothing. Full-screen movies draw the text in the lower part of the picture, in-mission transmissions draw it in a strip under the transmission window's picture, and with the classic interface the text appears at the bottom of the battlefield. The text follows the movie's own frame clock, so pausing or skipping keeps it in step.

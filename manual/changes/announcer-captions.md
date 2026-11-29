---
title: Add announcer captions
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
---

The ACCESSIBILITY options page has an **Announcer captions** row in the CAPTIONS group (off by default, `[Accessibility] AnnouncerCaptions`). With it on, each line spoken by EVA, CABAL or a scripted mission voice also shows as text in a strip at the bottom centre of the battlefield, with the speaker's name, for a few seconds; when several long lines would not fit the strip, the oldest give way. The line is copied to the chat panel (Backspace) with the game time, and the strip shows with the speech volume at zero or with no audio device. The text comes from `Captions\<language>\speech.csv` beside the game; a line with no entry shows nothing. Caption size, Caption background and Speaker names apply to the strip as they do to cutscene captions.

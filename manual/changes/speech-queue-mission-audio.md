---
title: Queue consecutive mission speech lines and wait for campaign end audio
category: fix
release: 0.2.37
targets:
- type: action
  id: TACTION_PLAY_SPEECH
  effect: changed
- type: system
  id: campaign-progression
  effect: changed
---

Replaced the single-slot EVA/CABAL speech queue with a multi-slot FIFO queue so back-to-back
trigger lines (such as mission-start briefings and Firestorm GDI 04's core-capture sequence) no
longer drop or overwrite one another while another line is active or waiting on `SpeakTimer`.
Singleplayer campaign win/lose transitions now allow up to 15 seconds for queued dialogue and end
announcer lines to finish instead of cutting them off after 2 seconds.

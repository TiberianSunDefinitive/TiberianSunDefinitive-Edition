---
title: CABAL can announce a defeat without naming Player 1
category: feature
release: 26.12.13
targets:
- type: system
  id: audio-options
  effect: changed
---

CABAL's stock recordings say "Player 1 was defeated" and "Player One has resigned" for every defeated or resigned opponent. With New announcer lines on, CABAL now plays `Speech\CABAL\VOX_PLAYER_WAS_DEFEATED.wav` and `Speech\CABAL\VOX_PLAYER_HAS_RESIGNED.wav` in their place when those files are present: generated lines that say "Player was defeated." and "Player has resigned.", as EVA's stock lines do. Without the files, or with New announcer lines off, CABAL speaks the stock lines as before. EVA is unchanged.

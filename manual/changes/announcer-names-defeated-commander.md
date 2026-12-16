---
title: The announcer names a defeated computer commander
category: feature
release: 26.12.17
targets:
- type: system
  id: audio-options
  effect: changed
---

When a computer house is defeated, EVA and CABAL now name its commander, for example "Colonel Traynor was defeated." or "Brother Malachi was defeated.", for the twelve default commanders. A computer without its own recording, such as one with a custom name from `[AI] AICommandersGDI` or `AICommandersNod`, or an unnamed one in Sole Survivor, Horde or a network game, is announced as "Computer was defeated." A computer is never announced as resigned. The lines play from `Speech\EVA\` and `Speech\CABAL\` (`VOX_DEFEATED_GDI_TRAYNOR.wav` to `VOX_DEFEATED_NOD_MOROS.wav` and `VOX_COMPUTER_WAS_DEFEATED.wav`) and need New announcer lines on; without a file the stock defeat line plays as before. A human opponent's defeat and resignation keep the stock lines, with CABAL's neutral recordings in place of "Player 1". The on-screen message names the same house as before.

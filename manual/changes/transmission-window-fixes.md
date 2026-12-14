---
title: Transmission window keeps its title, buttons and replay
category: fix
release: 26.12.13
targets:
- type: system
  id: v2-hud
  effect: changed
---

Three faults of the in-game transmission window from 26.12.12 are fixed.

- In the campaign and skirmish, Escape on a transmission again leaves the window on its last frame, paused, with **REPLAY** and **RESUME**. Since 26.12.12 it resumed the game at once.
- In a network game, Escape pressed while the emblem is held after "Transmission ended" closes the window quietly and does its usual job. It no longer says "Transmission aborted" and eats the key. While the chat line or the message log is open, Escape is left to them.
- A transmission with a small picture (the classic 140 x 110 movies without a remastered copy) is no longer shown in a window too narrow for its header: the window is always wide enough for the EVA or CABAL box, INCOMING TRANSMISSION, the Escape hint and readable REPLAY and RESUME buttons, with the picture centred in it.
- Those classic 140 x 110 pictures are shown at twice the 26.12.12 enlargement: 2x at 1920 x 1080, 3x at 2560 x 1440 and 4x at 3840 x 2160, so they keep about the same share of the screen at every resolution. The remastered HD transmissions are unchanged.

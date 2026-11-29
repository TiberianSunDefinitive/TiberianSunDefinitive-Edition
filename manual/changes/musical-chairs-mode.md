---
title: Add the Musical Chairs game mode (prototype)
category: feature
release: 0.2.14
targets:
- type: system
  id: starting-forces
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Musical Chairs is a skirmish and network free-for-all in which, at random moments and with no warning, every player and computer still in the match takes over another one's base, army, walls and credits. No player keeps their own holdings at a swap. Production under way is cancelled and refunded first. Players keep their colour, so the holdings they take on turn their colour. Whoever holds a house when it is destroyed is out, and the last one standing wins. The first swap comes 240 to 360 game seconds into the match, the next 120 to 300 seconds later, and every gap after that is 15% shorter, down to 45 to 90 seconds. The tracker at the top of the battlefield shows how many players are left and, for three seconds after a swap, whose holdings the local player took.

The mode is `[MusicalChairs]` in `MODES.INI` (`MusicalChairs=yes`); its values are in `[MusicalChairs]` of `MUSCHAIR.INI` beside the game (`FirstSwapSeconds=`, `SwapSeconds=`, `SwapShrink=`, `SwapFloorSeconds=`). Saves carry the mode's state; saves made before it load with the mode not started.
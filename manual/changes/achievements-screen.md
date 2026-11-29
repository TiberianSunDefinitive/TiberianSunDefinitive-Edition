---
title: Add the achievements catalog and screen
category: feature
release: 0.2.0
targets:
- type: system
  id: achievements
  effect: added
---

`ACHIEVEMENTS.INI`, beside the game, lists 85 achievements with their names, descriptions, tiers and conditions. Each profile keeps what it has earned in `ACHIEVE.INI` in its own folder. The Achievements screen, opened from the Statistics screen or the main menu footer, shows them by category, with a filter for unlocked and locked ones. Achievements that a profile's campaign record, statistics and World Domination Tour board already prove are unlocked silently the first time the profile is seen, with one summary line on the screen. Clicking the EVA or CABAL logo five times unlocks the hidden Voice Diagnostics achievement. Matches and missions played later unlock achievements the same way, from the records they leave, once the player is back in the menus; a missing or damaged catalog or progress file leaves the screen empty or reset, never broken.

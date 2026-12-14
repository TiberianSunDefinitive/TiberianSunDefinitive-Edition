---
title: Every defeated player is announced again
category: fix
release: 26.12.13
targets:
- type: system
  id: audio-options
  effect: changed
---

Since 26.12.12 the announcer named a defeated or resigned player only when it was the first human player in colour order, and never a computer player, because the lines for players two to eight do not exist in the game's speech. Every defeated or resigned opponent that is not an observer is announced again with "Player was defeated" or "Player has resigned", as in 26.12.11. With CABAL the stock lines say "Player 1".

---
title: The EVA and CABAL logo loses its bars and hides a duel
category: feature
release: 0.2.7
targets:
- type: system
  id: v2-shell
  effect: changed
---

The EVA and CABAL logo in the header of the v2 screens no longer shows moving bars while it speaks; its frame still lights up in the side's colour.

On the main menu, ten clicks in a row on the logo, each within 1.5 seconds of the one before and with no other click between them, open "EVA vs CABAL": a full-screen paddle-and-ball game that EVA (left, GDI amber) and CABAL (right, Nod red) play against each other while the menu music goes on. The scorer of each point, and now and then a player in a long rally, speaks a taunt from `Speech\Duel\EVA` or `Speech\Duel\CABAL`; its words show on screen when announcer captions are on or when the line cannot be heard. A match runs to 9 points and then starts again. The up and down arrow keys take over EVA's paddle until ten seconds pass without a key. Escape or any mouse click returns to the menu. Nothing is saved.

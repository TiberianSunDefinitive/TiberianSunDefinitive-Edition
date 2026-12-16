---
title: Share credits with allies, or give them some
category: feature
release: 26.12.17
targets:
- type: system
  id: team-credits
  effect: added
- type: command
  id: GiveCredits
  effect: added
- type: system
  id: v2-hud
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
- type: format
  id: save-games
  effect: changed
---

The skirmish, LAN and CnCNet lobbies have a row "Shared credits", off by default. With it on, mutual allies spend from one pool: the credits readout shows the team's funds, and a purchase is paid from the buyer's own credits first, then from the allies'.

With it off, a player can give credits to an ally. The new "Give credits" button on the command bar, or Ctrl+G, opens an arch of sums: 500, 1,000, 2,500, 5,000, 10,000, half or all. Both players see a message with the sum.

Computer allies take part in both. `spawn.ini` carries the row as `SharedCredits=`, saves carry it from save format 0x000251 (older saves load with it off), and a game mode can fix it with `Force.SharedCredits=`. The gift is a new network order, so every player needs the same version. See the Team credits page.

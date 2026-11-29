---
title: Waiting-for-players screen in the shell style
category: feature
release: 26.11.17
targets:
- type: system
  id: reconnect-dialog
  effect: changed
---

When a network game waits on a player, the old dialog with its small bars is replaced by a screen in the shell style over the dimmed match. It names who is not responding, by name and colour, lists every player with their state, the seconds since they were last heard and a signal meter, and shows the countdown to the automatic drop as a bar with the seconds left. A line says what happens at zero: who is dropped and whether the computer takes over their base or it is destroyed. A player can still be voted out with the Remove button beside their name, or the match left, with the same rules as before; the vote tally and the voters are shown. When no other player is heard at all, a hint says the local connection may be the one that dropped. The screen is redrawn on every pass of the wait, and the old dialog stays as the fallback when the shell cannot draw. Timeouts, who is dropped and the vote rule are unchanged.

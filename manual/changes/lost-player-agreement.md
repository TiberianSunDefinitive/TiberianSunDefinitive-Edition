---
title: Decide about a lost player by what the host hears
category: fix
release: 26.12.20
targets:
- type: system
  id: leaving-a-match
  effect: changed
- type: system
  id: reconnect-dialog
  effect: changed
- type: system
  id: network-packet-validation
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
---

The host decides who is removed from a running match by what reaches its own machine, not by what the others report. A silent player goes when the wait of `ReconnectTimeout` runs out, and a player who is still heard but holds the match up goes at the third full wait. When the host itself is silent, the next seat takes over about twelve seconds after the wait runs out. A player who quits goes, with their base, at the frame their exit order runs. A player who leaves by the reconnect dialog goes at once; before, the others waited until the time ran out. A player whose machine has to leave the match reads `Connection to the other players lost.`

When the countdown of the reconnect dialog ends, the host decides about the player your machine is waiting for: a silent one first, then one whose orders are missing, then the one furthest behind. Votes cast in the fifteen seconds before the dialog opens count.

The loading screen waits for a slow machine as long as it reports, also while its bar stands still because it lays out a random map again. A player lost there is removed about two seconds after the start unless their machine answers after all. An order that arrives too late is passed over and logged instead of ending the match, and the host removes a player whose order reaches it that late.

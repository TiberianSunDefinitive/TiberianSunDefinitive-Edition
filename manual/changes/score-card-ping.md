---
title: Ping on the in-match score card
category: feature
release: 26.11.17
targets:
- type: system
  id: multiplayer-score-screen
  effect: changed
---

In a network match the score card (Tab) has a PING column. Each remote human player's row shows a signal meter (good under 80 ms, fair under 160 ms, poor above), the smoothed round trip in milliseconds, the worst of the last 30 seconds and a loss or retry mark when packets had to be sent again. Your own row shows the input delay every player shares, in frames and milliseconds, and the footer explains the difference and names a relay route when the match uses one. Observers see every player's figure. The column does not appear in the campaign or in a skirmish against computers. It reads existing connection counters and sends nothing.

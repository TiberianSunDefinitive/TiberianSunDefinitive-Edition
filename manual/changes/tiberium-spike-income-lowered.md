---
title: Lower the Tiberium Spike income to 270 a minute
category: balance
release: 26.11.8
targets:
- type: system
  id: tiberium
  effect: changed
---

The Tiberium Spike in `TSPIKE.INI` pays `ProduceCashAmount=9` every 30 frames, down from 15: 270 credits per game
minute instead of 450, about 60 percent. The capture payment of 225 and the interval are unchanged. Megawealth's
`SpikeIncome=400` cap no longer binds, since a spike now pays less than the cap.

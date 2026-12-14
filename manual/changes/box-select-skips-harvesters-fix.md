---
title: '"Box select skips harvesters" works wherever the harvesters stand'
category: fix
release: 26.12.13
targets:
- type: key
  id: BoxSelectSkipsHarvesters
  effect: changed
---

A drag box or select-all-in-view with the option on still took the harvesters whenever another unit in the box was drawn before all of its harvesters (as a rule, one standing higher on the screen). The box now leaves its harvesters and Weed Eaters out whenever it holds any other unit, wherever they stand. A box of harvesters alone still selects them.

---
title: Fix HD structure bars, power readout, queue numbers and status icons
category: fix
release: 26.11.20
targets:
- type: system
  id: production
  effect: changed
---

With HD unit indicators on, the health bar over a structure is one continuous slanted isometric bar with a lit top, a shaded side and thin cuts between its blocks, in place of a chain of separate cubes; the filled part takes the condition colour and the lost part is plain dark, with no white flash. Unit and infantry bars start and end where the stock bar does, and the pips under a unit are separate small boxes rather than a run that looks like a second bar.

The power readout over a selected power plant is two centred lines, "Power: 191" and "Drain: 100", under the building's near corner instead of one run across its middle. Any readout with a line break is now drawn as several lines.

A queue number is drawn over a barracks or war factory only while that building is selected. A construction yard shows none, and neither does a helipad. The sidebar reserves no row of queue tabs while every tab has one queue. Build queues themselves are unchanged.

The repair wrench and the power-off bolt no longer spin or throb: like the stock art they keep their shape and change colour in seven steps, a wrench lying at 45 degrees and a bolt pulsing from yellow to blue-grey.

The power-off sign draws the yellow bolt on top of the red ring with the slash over it, as in POWEROFF.SHP, and the wrench and sign are the stock pixel size at any display height (they follow the world zoom, not the interface scale). The pips under a unit are upright two-pixel ticks with clear gaps, and the factory number moves left of the power-off sign.

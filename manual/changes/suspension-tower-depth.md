---
title: Keep bridge towers and lights in place
category: fix
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

When the base of a suspension bridge tower went below the screen, the road,
guardrail and braces could cut across the near pillar. Upright sprites now
keep their depth as the view moves past their base. Crossbeams and diagonal
braces sit behind the front pillar. The road and rail
continue across the pier, and the road shadow leaves the rear pillar
visible between the bars. The streetlights also sit farther from the
cable bulbs so their lights stay distinct at night.

Bridge lamps burn steadily after dusk. The wandering lights that appear
over glowing plants no longer float over bridge lanes or lit tunnel mouths.

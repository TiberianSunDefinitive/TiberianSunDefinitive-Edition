---
title: Tunnel traffic yielding, cliff leaps, digger recovery, and train self-healing
category: fix
release: 26.12.5
targets:
  - type: system
    id: movement-and-terrain
    effect: changed
---

Coordinates tunnel mouths and tubes by yielding to exiting vehicles, routing blocked units to free sibling exits, fanning scattered vehicles away from tunnel mouths, and pausing walk cycles while stalled inside tubes. Hover units stay snapped cleanly across bridges and tunnel occupation bits, cliff-leaping and subterranean units cleanly resume pending destination orders after interruptions or emergence, and damaged trains slowly self-heal back to full health.

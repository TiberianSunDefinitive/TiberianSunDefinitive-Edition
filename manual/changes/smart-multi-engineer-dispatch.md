---
title: Ration multi-engineer orders across nearby capture and repair targets
category: feature
release: 26.12.18
targets:
- type: system
  id: capture
  effect: changed
---

Ordering two or more selected Engineers onto a structure now assigns only the quota that structure needs (one Engineer normally, or the exact wear-down plus capture count under Multi-Engineer), distributes surplus Engineers across visible structures of the same capture or repair category within eight cells, and leaves unassigned Engineers holding position (peeling off one backup Engineer on a repeat click). Completing a capture, bridge repair, or allied restoration cancels redundant incoming allied Engineers on `MISSION_CAPTURE`, and an Engineer arriving at an already-intact bridge hut or full-health allied structure turns away instead of being consumed.

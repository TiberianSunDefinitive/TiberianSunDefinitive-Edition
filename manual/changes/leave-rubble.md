---
title: Permanent traversable rubble for destroyed structures
category: feature
release: 26.12.20
targets:
- type: key
  id: LeaveRubble
  effect: added
- type: system
  id: rendering
  effect: changed
---

Under Definitive rules, building types with `LeaveRubble=yes` convert on destruction into a permanent non-interactive rubble state on their rubble artwork frame that infantry can cross while vehicles remain blocked.

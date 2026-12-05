---
title: Snow trails take the tint of the snow round them
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the snow theatre, dirt road and trail pieces are mostly snow around their ruts. They were drawn without the slow tint and drift the snow beside them takes, so each trail cell showed as a slightly lighter or bluer diamond and the edge of every trail had a saw-tooth outline. They now take the same tint, soil bleeding and drift as the snow beside them, so the snow runs across the trail's edge without a step.

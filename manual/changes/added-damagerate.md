---
title: Independent animation DamageRate
category: feature
release: 26.12.18
targets:
  - type: key
    id: DamageRate
    effect: added
---

Negative values follow visual `Rate`. Zero disables periodic animation damage. Positive values apply periodic damage every `max(1, 900 / DamageRate)` frames. Restarted on `Next` transitions.

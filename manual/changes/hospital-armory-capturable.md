---
title: Make hospitals and armories capturable by default
category: feature
release: 0.2.0
breaking: true
migration:
- Add `Capturable=no` to a `Hospital=yes` or `Armory=yes` structure that must stay uncapturable.
targets:
- type: key
  id: Capturable
  effect: changed
- type: key
  id: Hospital
  effect: changed
- type: key
  id: Armory
  effect: changed
---

A structure that sets [`Hospital=yes`](/keys/hospital/) or [`Armory=yes`](/keys/armory/) and omits [`Capturable`](/keys/capturable/) is now capturable. An explicit `Capturable=no` still refuses capture.

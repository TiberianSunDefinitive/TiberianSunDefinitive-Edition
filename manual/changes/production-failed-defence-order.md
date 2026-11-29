---
title: Keep the factory when a defence order fails
category: fix
release: 0.2.40
targets:
- type: system
  id: production
  effect: changed
---

A structure order that cannot start no longer clears the factory that is already building another structure.

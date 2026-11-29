---
title: Exclude self when validating a landing aircraft's destination cell
category: fix
release: 0.2.36
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

An aircraft in the final landing phase of a normal move now excludes itself when rechecking
whether its destination cell is clear, preventing it from treating itself as a ground blocker upon
entering the cell and restarting landing-zone validation.

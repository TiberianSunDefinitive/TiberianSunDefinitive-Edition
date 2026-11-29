---
title: Refuse players on another version or architecture when a match connects
category: feature
release: 0.2.36
targets:
- type: system
  id: network-packet-validation
  effect: changed
---

A match now checks, as its machines connect, that every one runs the same version of the
game on the same architecture, and ends with a message when one does not. The check covers
matches started from a launch file as well as those arranged in the network lobby, which
already compared versions. Two machines on one version and architecture connect as
before.

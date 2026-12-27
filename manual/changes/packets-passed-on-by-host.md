---
title: Keep two players who lose each other in the match
category: fix
release: 26.12.20
targets:
- type: system
  id: leaving-a-match
  effect: changed
- type: system
  id: reconnect-dialog
  effect: changed
- type: system
  id: network-packet-validation
  effect: changed
---

When the packets of one player stop reaching another and the host still hears both, the host passes them on. The match stands still for about three seconds and nobody is removed; before, one of the two was. Orders take effect a little later for everybody until the two have heard each other without a gap for thirty seconds or longer.

A machine that loses the network for a moment sends on time again afterwards. Before, everything it sent stayed late until the match ended.

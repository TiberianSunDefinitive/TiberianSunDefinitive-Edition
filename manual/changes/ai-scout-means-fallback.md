---
title: Computer scouts no longer wait for a helipad
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

When a computer player has lost two scouts on one approach it switches to a hover unit or an aircraft for its next scout. If it has no factory that can build one yet (for example no helipad), it now sends an ordinary fast scout at once instead of waiting, and switches to the stronger scout once the factory stands. Campaign missions play as before.

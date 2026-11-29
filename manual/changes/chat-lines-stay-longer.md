---
title: Chat lines stay on screen longer
category: fix
release: 26.11.11
targets:
- type: system
  id: chat
  effect: changed
---

A player's chat line stays 18 seconds instead of 9, a little longer for a long line (one second per 20 characters past 60, up to 8 more). System notices keep `MessageDelay=`. Older lines stay readable in the chat log panel.

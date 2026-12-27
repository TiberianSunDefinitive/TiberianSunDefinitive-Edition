---
title: Chat breaks words wider than the message list
category: fix
release: 26.12.20
targets:
- type: system
  id: chat
  effect: changed
---

A word in a chat line that is wider than the message list is broken and goes on in the next line. A letter with an accent at the break is no longer lost.

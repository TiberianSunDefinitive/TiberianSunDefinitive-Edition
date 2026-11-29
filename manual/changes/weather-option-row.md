---
title: Add a Weather row to the Video options
category: feature
release: 26.11.22
targets:
- type: system
  id: ion-storms
  effect: changed
---

The Video options page has a new Weather row with Off, Light, Varied and Heavy. Light, the default, draws each environment's thin dusting and now and then a mild event. Varied draws the environment's whole range, Heavy makes events more frequent and stronger and the dusting denser, and Off draws none of it. The row only changes what this player sees; the weather cycle, the lobby's Active weather rule and saves are unaffected. It is kept in `[Video] Weather=`.

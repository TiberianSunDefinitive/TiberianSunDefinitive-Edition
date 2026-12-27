---
title: Limit the words and numbers read aloud
category: fix
release: 26.12.20
targets:
- type: system
  id: chat
  effect: changed
---

A chat line that is read aloud gives a word up to its 48th character and a number up to its 15th digit. Writing without spaces between words is read in parts, and nothing of it is left out. The line on the screen shows everything as it was written. The speech library that ships with the game has been rebuilt.

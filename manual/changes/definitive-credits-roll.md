---
title: Add the Definitive Edition roll to the credits screen
category: feature
release: 0.2.0
targets:
- type: system
  id: credits-screen
  effect: changed
---

The credits screen has a third tab, Definitive Edition, beside the Westwood Studios and OpenTS rolls. It credits the people and projects whose work this build includes, in sections by licence: the GPL engine and Electronic Arts source releases, permissive libraries, Electronic Arts assets (not covered by the GPL), community work, fonts, AI assistance, and a section of items whose author or terms are not yet confirmed. Short licence notices appear in full under their entries; long ones point to `LICENSE.md` and `OpenTS_THIRD_PARTY_LICENSES`. The tab is chosen like the others: click, Left and Right, Tab, or the key `3`. The entries live in one table, `DEFINITIVE_LINES` in `code/shellcredits.cpp`.

---
title: Read every continent in the tour map list
category: fix
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

The continent picker reads every `MAPS` entry, including map 0.
The shipped tour file lists North America there, so that continent
is offered beside Europe. Canceling the list is a negative value,
so choosing America no longer leaves the tour.

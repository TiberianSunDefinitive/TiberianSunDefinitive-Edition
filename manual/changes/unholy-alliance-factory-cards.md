---
title: Other side's buildings stay on the build list after the first one
category: fix
release: 26.12.17
targets:
- type: system
  id: sidebar
  effect: changed
---

The build list dropped the other side's barracks, war factory, radar, helipad and tech center
as soon as the house owned one, so a second could not be ordered. Factories and structures that
another type names as a prerequisite now stay listed however many the house owns. In Unholy
Alliance both sides' lists are shown in full, including the second power plant, walls, gates and
Mobile Construction Vehicle that were hidden before.

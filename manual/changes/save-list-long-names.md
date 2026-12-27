---
title: Take save files with long names in the save list
category: fix
release: 26.12.20
targets:
- type: format
  id: save-games
  effect: changed
---

A saved game whose file was renamed to something longer than 31 characters is listed, loaded and deleted under its full name.

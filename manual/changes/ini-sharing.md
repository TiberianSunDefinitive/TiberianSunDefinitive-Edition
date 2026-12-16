---
title: INI files and sections can share their contents
category: feature
release: 26.12.17
targets:
- type: format
  id: ini-syntax
  effect: changed
credit: [ZivDero, tomsons26]
---

An INI file can name other files to build on under `[$Inherit]` or to add under `[$Include]`, and a section can take the keys it lacks from others with `$Inherits`. Files that use none of these are read as before.

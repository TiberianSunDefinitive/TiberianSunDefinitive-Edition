---
title: Load theaters with far fewer failed file opens
category: fix
release: 26.11.1
targets: []
---

Loading a theater probed the search directories for every tile variant of every tile set, which made tens of thousands of failed file opens. The game now remembers which loose tile files exist for the theater being loaded. A loose tile file still overrides the same file in a mixfile.

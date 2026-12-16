---
title: Load games saved with an aircraft ordered off the map
category: fix
release: 26.12.17
targets: []
credit:
- ZivDero
---

A game saved while an aircraft held an order to move to or attack a location outside the map could not be loaded. A game saved from this version on loads, and the aircraft drops that order on its next frame, as it would have without the save. A save of that kind written by an earlier version still does not load.

---
title: Retry blocked same-zone paths before abandoning move orders
category: fix
release: 26.12.9
targets:
  - type: system
    id: route-search
    effect: changed
  - type: key
    id: CloseEnough
    effect: changed
---

Infantry, walkers, hovercraft, ships, and driven vehicles retain blocked same-zone orders and retry automatically at [`PathDelay`](/keys/pathdelay/) intervals (up to 10 attempts, reset on each new destination) instead of abandoning the order on the first failed search, while harvesters with no route to a refinery still reroute immediately. Within [`CloseEnough`](/keys/closeenough/), those same objects skip remaining retries and advance to the next queued waypoint or stop when untethered, on Move or Guard area missions, and not on a priority mission.

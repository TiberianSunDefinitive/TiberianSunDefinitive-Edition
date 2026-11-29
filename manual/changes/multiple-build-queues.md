---
title: Multiple build queues lobby rule
category: feature
release: 0.2.12
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
- type: format
  id: save-games
  effect: changed
---

The skirmish, LAN and CnCNet lobbies have a rule "Multiple build queues", off by default. With it on, under
the Definitive rules, each human player gets one build queue per production building of a kind, up to four:
every Construction Yard builds its own structure and its own defence at the same time, and likewise each
barracks, war factory and helipad. Numbered tabs above the build grid choose the queue that new orders, holds,
cancels and placing act on; the queue strip shows the head of every other queue. A unit finished in a queue
that is not chosen leaves at once; a finished structure waits until its queue is chosen. Losing a building
cancels its last queue with a refund. With the rule on, several factories of a kind no longer speed up one
queue. Computer players keep one queue per kind. The host keeps the rule as `[HostGame] MultipleQueues`;
CnCNet passes it as `MultipleQueues=` in `spawn.ini`. Saves carry the queues and the rule.

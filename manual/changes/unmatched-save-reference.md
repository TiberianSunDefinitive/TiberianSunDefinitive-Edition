---
title: Refuse a save with an unmatched object reference instead of exiting
category: fix
release: 0.2.41
targets:
- type: format
  id: save-games
  effect: changed
credit:
- ZivDero
---

A save whose objects all load but which refers to an object it does not contain used to show `Save game load failed!` and close the game. The load now fails like any other damaged save. The same applies to a scenario whose references do not resolve: it is reported as unreadable.

After a load that failed partway, a save request now writes nothing until a game is loaded or started.

---
title: Build the game as a 64-bit program
category: internal
release: 0.2.36
targets:
- type: format
  id: save-games
  effect: changed
breaking: true
migration:
- Replace Language.dll with the 64-bit copy built or shipped with Game.exe; the 32-bit Language.dll does
  not load.
- Every player in a match needs the same 64-bit build.
---

`Game.exe` and `Language.dll` are now 64-bit programs. The game is no longer held to the
32-bit limit of 4 GB of memory, which leaves room for higher-resolution art.

Saves of this version cycle made by the 32-bit builds still load. Saves written from now on
store object references in eight bytes on both builds, and a 32-bit build refuses a 64-bit
build's save. A 32-bit and a 64-bit build cannot play together. Recordings made by
earlier builds may not play back.

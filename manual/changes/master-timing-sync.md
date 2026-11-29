---
title: Apply timing changes on the same frame for every player
category: fix
release: 26.11.5
targets: []
---

In a network game the host used to change its frame rate setting as soon as it worked out a new timing, while the other players changed theirs only when the timing event ran a few frames later. For those frames the host's game clock advanced by a different amount per frame than the others', which can move truce, hill and drop-wave timers apart. The host now changes its frame rate setting when the event runs, on the same frame as everyone else.

A very slow connection could also make the host ask for an input delay of 252 frames at some send rates, which every player rejects as out of range. It now asks for at most 250.

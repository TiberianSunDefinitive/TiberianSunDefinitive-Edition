---
title: Raise the input delay at once after a network stall
category: feature
release: 26.11.5
targets: []
---

The host used to review the input delay only every 256 frames, so a lag spike was waited out several times over before anything changed. When the host has to wait a quarter of a second or more for the other players, it now sends a timing event straight away that raises the input delay by the length of the stall, up to half a second's worth of frames. The regular reviews cannot lower it again until the game has run for 30 seconds without a stall, after which it comes down one step every five seconds. The delay still changes on every machine on the same frame, so the game plays the same on all of them.

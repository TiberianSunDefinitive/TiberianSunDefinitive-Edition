---
title: Spread random multiplayer start positions apart
category: fix
release: 26.11.1
targets: []
---

A multiplayer map with fewer start positions than players gives the rest of the players open ground to start on. Each such start is now the best of several random candidates, the one farthest from the starts already chosen, and the search stops after a bounded number of tries on a map with no open ground. This changes where players start, so a game differs from earlier builds.

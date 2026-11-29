---
title: Agree which commands of a dropped player count
category: fix
release: 26.11.6
targets: []
---

When a player drops out of a game of three or more, the last packets they sent can reach some of the remaining players and not others, so the survivors could run different commands and fall out of sync. The survivors now tell each other how many of the dropped player's commands they hold, wait until every one has answered (at most ten seconds for a silent one), and all keep exactly the smallest count and discard the rest. The game waits for that exchange before it goes on. A command the other survivors lacked that had already run before the drop was noticed cannot be taken back; this needs the dropped player's packets to have been lost in a row. The exchange adds a packet type, so builds with and without it cannot join the same match. Two-player games and players who leave through the menu are unaffected.

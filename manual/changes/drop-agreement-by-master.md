---
title: Players are dropped by agreement through the match master
category: fix
release: 26.11.20
targets: []
---

A player who stops answering is no longer removed by each machine on its own timer. The machine that stalls holds its frames and reports to the match master. The master asks every machine for the last frame it ran and how many of the player's orders it holds, then announces one cut-off: the highest frame and the highest count. A machine that holds orders another lacks passes them on, and everybody removes the player at the same frame, so every machine runs the same orders. When two players cannot hear each other but both reach the rest, one of them is removed and the other stays: the master is never the one removed, then the player more machines cannot hear, then an observer, then the higher seat. The removed machine leaves the match instead of playing on alone. Before, such a game split three ways and ended in an out-of-sync report.

If the master itself stops answering, the lowest remaining seat takes over after about twelve seconds, and a machine that still hears the old master tells the new one it is the one cut off. A player who quits from the menu is removed by their exit order, which runs at the same frame on every machine; a sign-off that comes without one, as when a player gives up in the reconnect dialog, goes through the agreement. A two-player game drops the other player at once with its own numbers, since nobody else can be asked. A recorded game plays back the same orders at the same frames. This changes the network protocol: machines on an older build are refused when the match starts. The connection screen can read how far the agreement has got, for the screen restyle to show.

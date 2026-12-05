---
title: Play Sole Survivor with up to sixteen players
category: feature
release: 26.12.3
targets:
- type: system
  id: starting-forces
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
---

Sole Survivor and Sole Survivor: Deathmatch seat up to sixteen players, human or computer, in skirmish, the LAN lobby, CnCNet rooms and a launch file; every other mode keeps its limit of eight (a mode can still set `MaxPlayers=` in `MODES.INI`, up to sixteen). A map seats only as many players as it has start positions, except in Sole Survivor: the players a map has no start position for begin on open ground that the other starts can walk to, each as far from every start already taken as it can be, chosen the same way on every machine. There are sixteen player colours: the eight of before, unchanged, and Teal, Aqua, Lime, Crimson, Brown, Olive, Salmon and Charcoal, each a full house colour scheme (rules `[Colors]` names `PlayerTeal` to `PlayerCharcoal`; a rules entry of that name replaces it). The skirmish table lists the sixteen seats in two columns when the mode holds more than eight, and the LAN lobby shows all sixteen colours. `spawn.ini` takes sixteen seats (`Multi1` to `Multi16`, alliances up to `HouseAllySixteen`); start positions stay 0 to 7. A CnCNet or local-network room can be opened for up to sixteen players; a room of more than eight shows shorter seat rows. A spectator can pick any of the sixteen houses from the house list, and its switcher shows more than eight houses in two rows. The connection-problem and out-of-sync screens list every player, in compact rows past eight, so a stalled ninth or later player can be voted out. A time-limit match ranks every team on the score card. A LAN host that would have to send a seat list too long for one packet (a very long map file name with many seats) refuses to start instead of cutting players off the list. Games of eight or fewer players play exactly as before.

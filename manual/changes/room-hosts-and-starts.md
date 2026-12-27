---
title: Tie rooms to their host and starts to a ready player
category: fix
release: 26.12.20
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

The host of a CnCNet room is the operator of its channel, and a listed game without its host is not entered. In both lobbies a guest's game starts only after its player has said ready in that room, and on CnCNet only over the relay the room showed. A guest who has lost their seat leaves the room, at the start at the latest, and reads why.

On CnCNet the host's lobby stays open after the start until the server has taken it, and a guest who leaves or takes back their ready before that calls the start off. **LEAVE** and Escape leave a room at once, also while lines wait to be sent. After a stay as a guest the player's own choice of relay applies again.

An accepted Discord invitation looks for its room for 45 seconds instead of 25, and the lobby gives the reason when the room has closed or cannot be joined. The two players of a Discord match find their room with Discord invites off as well, and the search for a match ends when its room is left or could not be made. The Discord chat of a room moves to a new Discord lobby after somebody leaves, and a line sent during the move may not reach the other side.

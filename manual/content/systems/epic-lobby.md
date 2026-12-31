---
title: Epic lobby
summary: Host and join games over an Epic relay with an Epic account, with a list of open games and chat inside each game room.
category: multiplayer-networking
keys: []
related:
  - type: system
    id: cncnet-lobby
  - type: system
    id: private-play
---

**Test feature — requires legal clearance.** Enable `[Debug] Developer=yes` in `SUN.INI`, turn on **Epic online lobby** under **Options > Developer**, then open **Multiplayer** and select **Online · Epic** (`O`). The Epic lobby lists the games other players host with their Epic accounts. It is separate from [CnCNet](/systems/cncnet-lobby/): neither lobby lists the other's games. It needs the Epic relay helper (`Epic\epicrelay.exe` beside the game).

## Sign in

Everybody in the Epic lobby needs an Epic account, also for a game with a password. Select **Sign In** the first time; Epic's page opens in your web browser. After that the lobby signs in by itself. To use another account, select the **Epic** tile at the top right and choose **Switch Account**.

Your player name in the lobby comes from your Epic account name, shortened to what the game can show. The room's chat says which Epic account a player uses when the two names differ.

## Find a game

The list sorts, searches and filters like the CnCNet list and shares its settings. Instead of ping, it shows the host's broad region (`NA`, `EU`, `SA`, `APAC`, `ME`, `AF`, mapped from the host's Epic account country). It is refreshed about every 10 seconds. **Friends** leaves only games with a friend of your Epic account in them (as host or as a guest via Epic presence).

There is no public chat. Chat starts in the game room.

## Host a game

**Host Game** asks for a name, the number of players and an optional password. A room holds up to 16 players where the mode and the map allow it. The room then works like a [local network room](/systems/cncnet-lobby/#room-rules), with the same rules, computer players and ready check.

The game disappears from the list when the host leaves, and the room closes for everybody. A player the host kicks loses the seat and is removed from the game at Epic.

## What others can see

Epic keeps the list. Everybody in the Epic lobby can read what a listed game shows: its name, the map, the mode, the seated players' names, whether it has a password and the host's Epic product user ID, which leads to the name of the host's Epic account. The password itself is never sent.

Players in a room see each other's Epic account names and Epic product user IDs. All traffic between them, chat included, goes through Epic's relay and never directly from one PC to another, so players do not learn each other's IP addresses. Epic can see yours.

If the relay connection to a player drops, the helper tries to restore it. During a match the [reconnect dialog](/systems/reconnect-dialog/) applies its own limit.

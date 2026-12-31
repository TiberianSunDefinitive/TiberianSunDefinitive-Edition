---
title: Private Play
summary: Play a private two-player match over an Epic relay, joined by a friend code or Discord.
category: multiplayer-networking
keys: []
related:
  - type: system
    id: cncnet-lobby
  - type: system
    id: epic-lobby
---

Open **Multiplayer** and select **Epic Private Game**. Use the same game version and rules on both PCs. Each PC needs a configured Epic relay helper (`Epic\epicrelay.exe` beside the game). Two people can play, and the computer can take the other seats of the map. For more people, use the [Epic lobby](/systems/epic-lobby/), [CnCNet or Local Network](/systems/cncnet-lobby/).

## What the other player learns

The game stops if it cannot confirm a relay connection. It never tries a direct connection, neither in the room nor in the match. The game sends no IP addresses in the friend code or encrypted setup messages. Epic and the public servers that carry those messages can see your IP address.

Epic signs you in with a device ID. The host's game receives your persistent Epic product user ID when you request to join. Your game receives the host's ID after the host accepts. Once connected, the games also exchange their ping times to CnCNet's public relays, which can hint at the region each player is in. The same ID can identify a returning player.

## Connect to a friend

1. Choose **Host by Code** to open a two-seat lobby. Select **Copy** and send the friend code privately. To [invite a friend on Discord](/using/discord-invites/), choose **Host via Discord**.
2. The guest selects **Paste** or presses **Ctrl+V** for a friend code, or opens the Discord invite. A paste error appears in the code field. Select **Request to Join** when ready.
3. The guest sends the eight-character check code to the host in a trusted chat. Anyone with an invite can ask to join, so the host checks all eight characters before selecting **Codes Match - Accept**. If they differ, choose **Decline** and create a new lobby.

The friend code starts with `TSJ1E-` and expires after five minutes or the first valid request. The host has 90 seconds to approve a request. **Connected to your friend** means the games exchanged encrypted packets through the relay. **Leave** closes the link and retires the code.

## Play the match

1. The host selects **Open Game Room**. Both games change to the room, which works like a [local network room](/systems/cncnet-lobby/).
2. The host chooses the map and rules and can add computer players. The guest selects **Ready**.
3. The host selects **Start Game**. The match uses the same relay connection and is encrypted between the two games.

Leaving the room ends the connection for both players. After a match, make a new friend code to play again.

If the relay connection drops, the helper tries to restore it for up to 60 seconds. During a match the [reconnect dialog](/systems/reconnect-dialog/) also applies its own limit.

## Compare Epic with CnCNet

Once connected, the screen lists the round trip between the two players through the Epic relay and through the four best CnCNet relays both can reach. A lower number responds faster.

- The Epic figure is measured between the two games. Epic picks its relay and offers no list to choose from.
- A CnCNet figure adds both players' pings to that relay. A relay that ignores pings is not listed. `PingUnofficialRelays` under `[CnCNet]` in `SUN.INI` decides whether the community's relays are included.
- The two are measured differently, so a difference under 15 ms counts as equally fast. The comparison covers delay only, not lost packets.

If CnCNet is faster, **Use Best CnCNet Relay When I Host** selects the first relay in the list for the CnCNet rooms you host. To change it, choose **Relay Server** in a room or in the lobby's settings.

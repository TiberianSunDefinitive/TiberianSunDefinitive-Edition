---
title: CnCNet and local network lobbies
summary: "The lobbies for CnCNet and local network games: chat, the game list, rooms and their start, player names, online settings, Discord status, and the classic network lobby."
category: multiplayer-networking
keys: []
related:
  - type: system
    id: v2-shell
  - type: system
    id: chat
  - type: format
    id: spawn-ini
  - type: using
    id: discord-invites
  - type: using
    id: discord-overlay
---

## Chat and game list

The chat beside the CnCNet game list opens in CnCNet's General chat (`#cncnet`) the first time, and when a saved channel is no longer one the lobby knows. The game's own Tiberian Sun lobby is one arrow press away, and the lobby shown last is remembered under `ChatLobby` in `[CnCNet]` in `SUN.INI`. Switching channels waits briefly before the game asks the server to join, so stepping past channels does not flood it. When the server throttles channel changes the lobby counts the wait down and retries, and a failed join is reported instead of leaving the lobby at JOINING.

The list of open games has column headings for name, host, map, players and, on CnCNet, the ping to the game's relay. Clicking a heading sorts by it, clicking again reverses the order, and a third click returns to the default, which lists games that can be joined first and the fullest at the top. A search box matches a game's name, host or map. Filters leave out games with a password, full games, locked or saved games, games on another version, and games with no friend in them. The sort and the filters are kept under `[CnCNet]` in `SUN.INI`; the search text is not.

## Room rules

Every new skirmish, local network and CnCNet match is played on the Definitive rules. A room has a **Game** line with the mode and the game, Tiberian Sun or Firestorm. The host picks it and guests see it; a guest without Firestorm installed cannot ready up for a Firestorm room. The room also carries a **Time limit** line, and rules such as Multiple build queues. With Orbital Drop picked, every seat shows as GDI. The room's rules reach the guests with the rest of the match options.

## Joining and starting

A room takes only players with the same version of the game. The host of a CnCNet room is the operator of its channel. A listed game whose host is not in its channel is not entered: the lobby says "Could not join: The game is no longer open." When the server does not make a player the operator of a new room, the lobby says "The game could not be created. Try again."

A guest's game starts only when the guest has said ready in that room and the host's list shows the seat ready. On CnCNet the start also has to name the relay the room showed. Otherwise the guest leaves the room and the lobby gives the reason.

On CnCNet the host's lobby stays open after **START GAME** until the server has taken the start, usually for some seconds and at most until 30 seconds after the last line went out. A guest who leaves or takes back their ready before the start has gone out calls it off, and the host's lobby says so. Sides and colors that were left to chance are then random again, and after somebody has left, every guest has to say ready again. A player who comes in once the start is on its way is put out of the room. While a version 2 relay is still being asked for the ports, a newcomer gets a seat instead: the start is called off, and everybody has to say ready again. When the host's connection is lost before the start has gone out, no match starts and the host is out of the room.

Lines to CnCNet go out at the pace the server takes them. Each line counts two seconds, and one more for every 120 characters, and the lobby runs about ten seconds ahead of that count. The start can therefore reach a guest some seconds after the click when several players have just said ready.

**LEAVE** and Escape leave a room at once, also while lines wait to be sent. The host cannot leave while the start is on its way. After a stay as a guest the player's own choice of relay applies again.

## Local network lobby

A lobby on the local network makes a key when it opens and signs every line with it. A name belongs to the first computer heard using it, until that player leaves or has been silent for 12 seconds. A player who comes online under a name in use gets another one, the first 14 characters of the name and two digits, and can pick a new name afterwards; a name in use is refused. When two players go on under one name, the lobby says so.

A guest enters a room when its host lets them in, and the lobby gives up a game that does not answer within 15 seconds. The password of a room is not sent over the network; the guest proves that they know it. A player can neither say ready nor start while their own lobby does not know the computer behind every seat, or while another computer uses the name of a seated player as well. The message names that player.

A guest who is missing from the host's list of seats leaves the room. So does a guest who has heard nothing from the host for 15 seconds, and reads "The host has closed the game."

The lobby stays closed when another program uses its port or when Windows cannot make the key, and its window gives the reason. Players and rooms of version 26.12.19 and older are not listed; the lobby says once that another version is on the network.

## Online settings

By default, the main menu signs in to CnCNet with your active player profile. Other players can see your nickname. The game adjusts it to fit CnCNet's 16-character limit and naming rules. To change it, use **Player Profiles**. The main menu counts compatible rooms with a free seat, including passworded rooms.

Under **Options > Online**, turn off **Stay connected outside the lobby** to disconnect on leaving the lobby and stop background sign-in. Turn off **Connect automatically** to choose when to sign in. The **Internet** group links to Epic's terms and privacy policy.

The online settings also control private messages, join notifications, other games in the room list and local network ports. Everyone on a local network needs the same lobby port. The host sets the match port.

## Invite a friend

1. Choose **Invite a Friend** from Multiplayer (`Q`), the CnCNet lobby or a room you host. Use the list on the left or press `Tab` to change services.
2. Under Discord or Epic Games, select a friend and choose **Host & Invite**. For Steam or a room code, use the button described below. This opens CnCNet room setup. Check any selected recipient, set an optional password, then confirm. If you already host a room, select the friend and choose **Invite**.
3. The guest accepts the invitation or pastes a room code. The game looks for the host on CnCNet and joins the room. Both players need the same game version and rules. The match uses the room's CnCNet relay.

| Method | What you need |
| --- | --- |
| [Discord](/using/discord-invites/) | Link Discord through the bridge and enable Discord status and invites. Choose a friend from the list. |
| Epic Games | Both players select **Sign In to Epic** on this tab once and allow the game to see their friends. Sign-in opens in the web browser. Only friends who have done the same appear. To receive an invitation, a friend must be in the menus. |
| Steam | Select **Host & Open Steam Chat**, or **Copy & Open Steam Chat** if you already host a room. The game copies a room code and opens your Steam friends list. Paste the code into a chat. The guest copies it and chooses **Steam** and **Paste & Join**. Neither player needs to own a game on Steam. A Steam-enabled build launched through Steam lets you select a friend in the overlay instead. |
| Room Code | Select **Host & Copy Code** or **Copy Room Code**. Send it privately. The guest chooses **Room Code** and **Paste & Join**. This works without a linked social account. While the code is active, the tab also shows it as a [QR code](#scan-a-room-code). |

**Keep invitations private.** Anyone with a valid code can request entry, including to a passworded room. The host sends the password to the invited game automatically through an encrypted exchange. The code itself carries no password. CnCNet still receives the password when the guest joins. Codes last up to five minutes. **Revoke Invites** stops new requests. It cannot take back a password a guest has already received. Leaving, filling the room or starting the match also ends invitations.

### Scan a room code

The QR code on the **Room Code** tab contains the same text as **Copy Room Code**. Scan it with a phone camera, then send the text to the guest's PC through any messaging app. Scanning it does not join the room. The guest still needs **Paste & Join** in the game. Copy or share the scanned text; do not use a web search that the camera app may offer, because that sends the code to the search service.

The QR code disappears when the code expires or you revoke it. Close the tab while streaming, because viewers can scan it.

The chat command `/invite NAME` sends a room notice only. You can also click a player to send a private message or use `/msg`, `/friend`, `/unfriend` and `/help`.

## Discord

With **Discord status** on, Discord can show your lobby and player count. The optional bridge synchronizes room chat with a Discord lobby. Incoming lines start with `[Discord]`. When someone leaves, the host changes the shared chat code. A message sent during the change may miss the other side.

To play one friend over an Epic relay instead, open [Private Play](/systems/private-play/) from **Epic Private Game**.

## Classic network lobby

At a [play resolution](/keys/screenwidth/) of 640 by 400 or less, or when the menu screens cannot be drawn, the game shows its classic main menu, and the network entry of that menu opens the classic network lobby. Its rooms and those of the local network lobby are separate: neither lobby lists the other's. Matches that are already running are not listed.

The host's list decides who has a seat. A player the host kicks loses the seat at once. A player who asks to join again gets a new seat in place of the old one. Names are compared without regard to upper and lower case. The host refuses a name the room already has, a game of another version, and a game with other rules, art or AI data. At most two players can have the same serial number; a game without one is not counted. A request to join ends after 10 seconds without an answer ("Other system not responding!"). When the host leaves, the room closes, and a player waiting to enter it reads "Game was cancelled."

A guest can accept once their machine knows every player on the host's list; until then the lobby says "Not every player is known yet. Try again in a moment." Accepting is also refused when the room plays one of the game's own maps that the guest does not have, or when the guest's list holds a different map of their own under the same file name; the message then asks the guest to rename theirs. After a change of seats every guest has to accept again. The start waits until every guest has the last options, 8 seconds at most. At most 16 can play, and the people in the room and the computer players take 17 seats at most.

The host sends any other map to the guests who do not have it, and the picture of a random map to all of them. A map can be 12 MiB at most and is stored only when all of it has arrived, in the [user data directory](/using/command-line/user-directory/) or, when none is named, beside the game. `LANMAPS.TXT` in the same folder lists the maps that came from a host. A map of the player's own is never replaced.

The other players read the first 111 characters of a chat line.

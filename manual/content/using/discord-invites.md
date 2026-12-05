---
title: Discord invites
summary: A room on CnCNet or the local network shows on the host's Discord profile with a Join button, and a friend who joins from Discord lands in that room's lobby.
category: troubleshooting
source_files:
  - code/discordjoin.cpp
  - code/discordrpc.cpp
  - code/shellcncnet.cpp
  - code/shellmenu.cpp
related:
  - type: using
    id: debug-logging
---

Discord invites get a friend into a room that already exists. They change nothing about how the match starts: the room still writes the match for the spawner and plays over the relay or the local network as before.

Unfinished: the Discord side has not been tried with this build. The game sends the party, the ticket, the subscriptions and the answers to join requests in the form the older Discord client library used, but whether Discord still shows a Join button for the game, delivers join events, starts a closed game, or sends invitations from its friend list is not confirmed. The Discord behaviour described below is what the game expects, not what has been observed.

## What the host sees

While you host a room that has a free seat, your Discord profile shows the room's size, for example "2 of 4", with a Join button for your friends. A friend can also ask to join. When they do, a banner in the room names the Discord user and offers Accept and Refuse. Accept lets Discord hand the friend the room's ticket. Refuse closes the request. The room itself has no other approval step; once the friend is in the lobby, joining is the lobby's normal join.

A full room, a room that is starting, and a room you have left show no Join button.

There is no Invite on Discord button in the room: the game has no way to pick a friend over the local Discord connection. Discord's own Invite in its friend list may work while you are in a joinable party; that is not confirmed.

## What the friend sees

When the friend clicks Join in Discord (or accepts an invitation), the game receives the ticket. If the game is closed, Discord is expected to start it through the launch command below. In the main menu a new entry, Join a friend, appears. If the ticket is for a different game version or different rules files than the friend's, the entry says so and cannot be used; nothing else happens. An unused entry goes away after two minutes.

Clicking the entry opens the CnCNet lobby, or the local network lobby for a LAN room. In the CnCNet lobby the friend signs in as usual. When the room is found the game asks whether to join it, by the room's name, and joins only on Join. A room that is full, locked, or running is reported with its reason. The search gives up after 25 seconds. A password-protected room still asks for its password.

If the game is already in a lobby when the invitation arrives, the same question appears there.

## What the ticket holds

The join secret is `TSJ1`, the kind of lobby, a random 128-bit room token, the build id and a digest of the base rules. It never holds an address, a host or player name, a room name or an account detail. The token means nothing outside the host's machine and the lobby the room lives in: the room's channel name is derived from it, so only a player signed in to that lobby can find the room, and only by asking. Whoever holds a leaked ticket can ask to join and nothing more.

## Settings

Two switches in the DISCORD group of the Interface page of the options (also over a running match), and the same two in the CnCNet and local network lobbies' settings:

- Discord status (Show detailed status in Discord in the lobbies). Off sends nothing: no status, no party, no ticket.
- Discord invites, on by default and below the first. Off keeps the status but sends no party or ticket, and the game neither listens for join events nor registers its launch command.

Both belong to the whole game and are saved under `[Discord]` (`Status`, `Invites`, `AppId`) in `SUN.INI`, and also under `[CnCNet]` (`DiscordStatus`, `DiscordInvites`, `DiscordAppId`) for the CnCNet client and earlier builds. A switch is on unless either section turns it off. A background test run takes no part in Discord whatever either section says.

With Discord invites on, the game registers a launch command for its Discord application under `HKEY_CURRENT_USER\Software\Classes\discord-<application id>`, so that Discord can start the game from a Join click.

## Limits

- The match start is unchanged. A friend still needs the room's map.
- The rules digest in the ticket covers the base rules, art, AI and mode files and the build. The full match check at the start of the match is unchanged and still refuses a mismatch.
- Requests to join are limited: one per user at a time, ten seconds apart per user, eight in thirty seconds from everyone, four waiting, and each lapses after a minute. Join events from Discord are accepted two seconds apart.

## Log lines

The debug log has `Discord:` lines for the pipe opening, the subscription to join events, the launch command, a join invitation or request received or dropped, and a request accepted or refused. They never contain the ticket, the application id, or any user name.

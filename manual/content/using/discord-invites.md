---
title: Discord invites
summary: Rich Presence invites, Discord Social SDK account linking, in-room friend invites, synchronized lobby chat, and matchmaking in the CnCNet and LAN lobbies.
category: troubleshooting
source_files:
  - code/discordjoin.cpp
  - code/discordrpc.cpp
  - code/discordsocial.h
  - code/discordsocial.cpp
  - code/shellcncnet.cpp
  - code/shellmenu.cpp
  - code/shellsetup.cpp
related:
  - type: using
    id: debug-logging
  - type: using
    id: discord-overlay
---

Discord integration combines two parts without linking Discord's SDK into `Game.exe`: local Discord desktop IPC (`discord-ipc-N`) for lightweight Rich Presence and profile Join tickets (`TSJ1`), and an optional out-of-process bridge (`Discord/discord-bridge.exe` with Discord Social SDK `v1.10.19337` in `discord_partner_sdk.dll`) for Discord sign-in, friend invites inside CnCNet rooms, synchronized Discord lobby chat, and deterministic matchmaking. Nothing changes how a match launches or runs: rooms still write the match for the spawner and play over CnCNet relays or LAN as before.

## Local Rich Presence and profile Join (`TSJ1`)

While you host a CnCNet or LAN room that has a free seat, Discord desktop IPC shows the room's size (for example "2 of 4") with a Join button on your profile. When a friend asks to join, a banner in the room names the Discord user and offers Accept and Refuse; Accept lets Discord hand the friend the room's `TSJ1` ticket, and regular lobby join checks still apply. A full room, a starting room, and a room you have left clear the Join button.

When a friend clicks Join in Discord or accepts a `TSJ1` invitation:

- If the game is closed, Discord starts it via the registered `discord-<application id>` URL handler and shows **Join a friend** on the main menu (expiring unused after two minutes).
- If the build or base rules digest differs, the menu notes the mismatch and refuses to join.
- Clicking **Join a friend** opens the CnCNet or LAN lobby and looks for the room for up to 45 seconds; a host repeats its entry in the CnCNet list every 30 seconds. The lobby then prompts by room name, and for the password if there is one. After the prompt the room is looked up again, and when it has closed or cannot be joined, the lobby gives the reason.

## Discord Social SDK bridge (`Discord/discord-bridge.exe`)

When `Discord/discord-bridge.exe` is present beside `Game.exe`, `Game.exe` spawns it on demand over UTF-8 JSON-lines stdio pipes (`Game.exe` never loads `discord_partner_sdk.dll` into its own process):

- **Account connection (Options -> Interface -> DISCORD)**: **CONNECT DISCORD** starts an OAuth2 PKCE browser flow and saves the sign-in to `Discord/Profiles/discord_auth.ini`; once linked, your display name and connection status show directly in Options (`DISCONNECT` signs out and clears saved state). The saved sign-in opens only for the Windows account that made it, on the same computer: a game folder copied to another account or computer starts signed out. Provisional guest authentication (`auth_provisional`) is also supported by the bridge protocol.
- **In-room friend invites (`INVITE DISCORD`)**: inside any online CnCNet room, **INVITE DISCORD** opens an overlay listing Discord friends with Online / In Game / Offline status and one-click **INVITE** buttons (prompting to connect Discord first if not signed in). Incoming invites show a **DISCORD INVITE** modal with **JOIN** and **DECLINE**.
- **Synchronized room lobby and chat (`TSRL2`)**: active online CnCNet rooms automatically bind to a Discord Social SDK lobby of their own (`TSRL2-<value>-<build>`) via `CreateOrJoinLobbyWithMetadata`, syncing room metadata and bridging Discord lobby chat messages into the in-game room chat as `[Discord] <author>: <text>`. The value is random, and the host gives it only to the people in the room. After somebody leaves, the host picks a new one and the chat moves to a new Discord lobby, usually within half a minute; a line sent during the move may not reach the other side.
- **Discord matchmaking (`DISCORD MATCH`)**: in the online CnCNet lobby, **DISCORD MATCH** (or **CANCEL MATCH** while active) searches/creates a lobby under the deterministic bucket `TSMM1-<build>-<rules>` via `CreateOrJoinLobbyWithMetadata`. One matched peer is elected to auto-host a 2-player CnCNet room (`Match-<nick>`) and publishes its `TSJ1` join secret in lobby metadata so the other peer automatically locates and joins the room. The search ends when the room cannot be made or is left.

Automated test suites exercise the protocol, lobby key formatting, and host-election helpers offline without connecting to live Discord servers; live end-to-end Discord traffic depends on the local Discord desktop client and Discord services.

## What the ticket holds

The join secret `TSJ1` carries the lobby kind, a random 128-bit room token, the build id, and a digest of the base rules. It never holds an IP address, host/player name, room name, or account detail. The room's IRC/lobby channel name is derived from the token so only players signed in to the same lobby can locate the room.

## Settings

The **DISCORD** group on the Interface page of Options (and in-game pause Settings), mirrored to the CnCNet and LAN lobby settings, holds:

- **Discord status**: off stops all Discord IPC and bridge activity (no status, party, invites, or matchmaking).
- **Discord invites** (on by default): off keeps status active without publishing joinable party secrets or listening for join events, and skips registering the `HKEY_CURRENT_USER\Software\Classes\discord-<application id>` launch command. The two players of a Discord match find their room with the setting off as well.
- **Discord account** and **SOCIAL SDK** status (shown when `Discord/discord-bridge.exe` is installed): connect/disconnect account and inspect connection errors or Windows compatibility warnings.

Settings persist in `SUN.INI` under `[Discord]` (`Status`, `Invites`, `AppId`) and `[CnCNet]` (`DiscordStatus`, `DiscordInvites`, `DiscordAppId`). A background test run disables Discord integration regardless of INI values.

## Limits

- Guests still need the host's map; the full start-of-match hash check still enforces identical rules, art, AI, mode files, and build.
- Join requests over local IPC are rate-limited (one per user at a time, 10 seconds apart per user, 8 in 30 seconds total, max 4 pending, 60-second expiry; join events accepted 2 seconds apart).

## Log lines

The debug log records `Discord:` and `DiscordSocial:` lines for IPC pipe opening, launch command registration, `discord-bridge.exe` spawn and exit, OAuth/provisional auth state transitions, matchmaking (`TSMM1`), room lobby sync (`TSRL2`), and invite send/receive/accept events, without logging tokens, secrets, or credentials.

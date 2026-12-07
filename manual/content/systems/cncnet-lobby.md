---
title: CnCNet and local network lobbies
summary: "The lobby screens for CnCNet and local network games: chat channels, the game list, room rules, the player's online settings and the Discord status."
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

## Online settings

The Online page of the options and the lobby's settings window carry the settings of the CnCNet client's own CnCNet tab: skipping the name prompt, staying connected outside the lobby, writing the game's folder to the registry, detailed Discord status, game invitations from friends only, no pop-ups for private messages, who may send private messages, and which other games' rooms to list. The player's name and the local network's lobby and match ports are typed in on the same page; every machine on a network must use the same ports. In the lobby, clicking a player starts a private message, and the chat takes `/msg`, `/friend`, `/unfriend`, `/invite` and `/help`.

## Discord

With the Discord app running on the same machine, local Discord IPC shows what you are playing on your profile, and a room you host displays its size and a Join button (`TSJ1` ticket). A friend who clicks Join gets a Join a friend entry in the main menu, which opens the right lobby and prompts before joining the room. The ticket holds a random room token, the build id and a rules digest, and never an address or a name. **Show detailed status in Discord** turns status off, and **Discord invites** underneath turns invitations off.

When the optional `Discord/discord-bridge.exe` companion is installed, the CnCNet lobby also integrates with Discord Social SDK `v1.10.19337`:

- **CONNECT DISCORD** (on Options -> Interface -> DISCORD, or when prompted in CnCNet) connects your Discord account via OAuth2 PKCE (`Profiles/discord_auth.ini`).
- **INVITE DISCORD** inside a room opens a Discord friend browser with one-click invite sending, while incoming invites display an in-game **DISCORD INVITE** Join/Decline dialog.
- Active online rooms bind to a synchronized Discord lobby (`TSRL1`) and relay Discord lobby chat messages into room chat as `[Discord] <author>: <text>`.
- **DISCORD MATCH** in the online CnCNet lobby searches or creates a deterministic matchmaking lobby (`TSMM1-<build>-<rules>`), elects a host to create a 2-player CnCNet room, and moves both matched players together into the room automatically.

[Discord invites](/using/discord-invites/) and [the Discord overlay](/using/discord-overlay/) cover setup, settings, and troubleshooting.

---
title: Discord Social SDK bridge, in-room invites, lobby sync, matchmaking, and overlay hardening
category: feature
release: 26.12.6
targets:
  - type: system
    id: cncnet-lobby
    effect: changed
  - type: system
    id: v2-shell
    effect: changed
---

Adds an optional out-of-process Discord Social SDK v1.10.19337 companion bridge (`Discord/discord-bridge.exe` + `discord_partner_sdk.dll`, spawned over UTF-8 JSON-lines stdio pipes so `Game.exe` never links the proprietary SDK directly), paired with local Discord IPC (`discord-ipc-N`) improvements:

- **Account connection (Options -> Interface -> DISCORD)**: `CONNECT DISCORD` signs in via OAuth2 PKCE browser flow, saves refresh credentials in `Profiles/discord_auth.ini`, supports provisional guest tokens (`auth_provisional`), and shows live connection state (`DISCONNECT` clears state).
- **Windows compatibility shim warning**: Options -> Interface checks `AppCompatFlags` via `Overlay_Hostile_Compat_Layer()` and warns (`OVERLAY BLOCKED`) when `RUNASADMIN`, `16BITCOLOR`, `256COLOR`, `640X480`, `8And16BitTimedPriSync`, or legacy OS modes block Discord's overlay from attaching to `Game.exe`.
- **In-room friend invites (`INVITE DISCORD`)**: CnCNet rooms include a Discord friend browser with one-click invite sending and an in-game `DISCORD INVITE` Join/Decline dialog.
- **Synchronized room lobbies & chat (`TSRL1`)**: active online rooms bind via `CreateOrJoinLobbyWithMetadata` (`TSRL1-<channel>-<build>`) and bridge Discord lobby chat into room chat as `[Discord] <author>: <text>`.
- **Discord matchmaking (`DISCORD MATCH`)**: matches players on identical build + rules (`TSMM1-<build>-<rules>`), elects a host to create a 2-player CnCNet room, and auto-joins the peer.
- **Static-menu overlay keepalive**: `Keepalive_Present_Due` emits DXGI keepalive presents on foreground static menus even before `DiscordLoaded` flips true so overlay hooks do not starve.
- **In-game attribution**: adds the `Discord Social Bridge` section (`discord-bridge.exe`, Discord Social SDK v1.10.19337, and third-party open-source disclosures in `Discord/License-Notices.txt`) to the Definitive Edition credits roll.

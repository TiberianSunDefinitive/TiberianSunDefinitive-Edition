---
title: Discord invites
summary: Send and accept Discord invitations to CnCNet rooms or private Epic games.
category: troubleshooting
source_files:
  - code/cncnetinvite.cpp
  - code/discordjoin.cpp
  - code/discordprivate.cpp
  - code/discordrpc.cpp
  - code/discordsocial.h
  - code/discordsocial.cpp
  - code/p2pinvite.cpp
  - code/privateplay.cpp
  - code/shellcncnet.cpp
  - code/shellmenu.cpp
  - code/shellp2p.cpp
  - code/shellsetup.cpp
related:
  - type: system
    id: cncnet-lobby
  - type: system
    id: private-play
  - type: using
    id: debug-logging
  - type: using
    id: discord-overlay
---

- **For a CnCNet room**, choose **Invite a Friend** on the Multiplayer menu or in the [CnCNet lobby](/systems/cncnet-lobby/). Both players join the same CnCNet room. These invitations use `TSJ2C-` tickets and require no Epic relay helper. The room password stays out of the ticket.
- **For a private game with one friend**, choose **Epic Private Game**. Both players need [Private Play](/systems/private-play/) with the Epic relay helper.

## Before you start

Both players need the same game version and rules. In **Options** under **Online**, turn on **Discord status** and **Discord invites**. Turning off **Discord invites** keeps status updates on. Turning off **Discord status** also disables invitations.

Use the Discord desktop app to join from a profile. To send or review a friend invite inside the game, use the matching Discord bridge (`discord-bridge.exe` and `discord_partner_sdk.dll` in the game's `Discord` folder). Choose **Connect Discord** and approve sign-in when prompted. The bridge protects the saved sign-in for your Windows user. **Disconnect** in Options clears it.

## Share a private lobby

1. Select **Host via Discord**. Once the code is ready, the game gives Discord the invite and adds **Join** to your profile. The ticket contains no player name, Epic user ID or IP address.
2. With the bridge installed, select **Invite** beside your friend's name. **Close** returns to the lobby and keeps profile sharing on. Choose **Invite Friend** to reopen the list.
3. Your friend can also use **Join** on your profile. If Discord requests permission, choose **Allow** to share the invite or **Refuse** to turn them down.

**Host by Code** keeps the invite off your Discord profile until you select **Share on Discord**. **Hide Join** stops profile sharing. Anyone with a copy can still request a connection until the code expires or you **Leave**.

## Accept an invite

1. For an in-game friend invite, select **Review Invite** on the main menu. Choose **Review** to retrieve the ticket from Discord or **Decline** to dismiss it. If you used **Join** on a Discord profile, skip this step.
2. Choose **Join a Friend**. A room invite opens CnCNet. A private invite opens **Epic Private Game**, where you can also review a pending private invite. Choose **Get Discord Invite** if shown, then **Review Discord Invite**.
3. For Private Play, choose **Request to Join** to contact Epic. [Compare the check code](/systems/private-play/#connect-to-a-friend) before the host accepts, even if the host already allowed the Discord request.

## If the invite fails

- Ask the host for a fresh invite. OpenTS rejects older CnCNet and LAN room tickets (`TSJ1C-` and `TSJ1L-`) and direct codes (`TSJ1P-`) for Discord friend invites.
- The main-menu offer expires after two minutes. If Discord cannot retrieve the ticket within 30 seconds, request a new invite. Check that both players use the same version and rules.
- If the Epic helper is missing or the relay fails, the private invitation stops.
- If **Invite Friend** is missing after you start sharing, check the Discord bridge files. If Discord cannot confirm delivery, check with your friend before sending again. The [debug log](/using/debug-logging/) records desktop connection and bridge events under `Discord:` and `DiscordSocial:`.

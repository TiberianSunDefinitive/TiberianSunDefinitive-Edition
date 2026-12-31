---
title: Invite friends to CnCNet games and private Epic games
category: feature
release: 26.12.20
targets:
- type: system
  id: cncnet-lobby
  effect: changed
- type: system
  id: private-play
  effect: changed
- type: system
  id: v2-shell
  effect: changed
- type: key
  id: StayConnected
  effect: changed
- type: key
  id: Invites
  effect: changed
- type: key
  id: DiscordInvites
  effect: changed
- type: key
  id: EpicInvites
  effect: added
breaking: true
migration:
- Use Invite a Friend in CnCNet in place of Discord Match. Make a fresh invitation because older CnCNet and LAN tickets have expired.
- To keep your profile offline on the main menu, turn off Stay connected outside the lobby under Options > Online.
- To play a private game over Epic, configure the Epic relay helper on both PCs.
---

**Invite a Friend** opens the service picker. Invite a specific friend to a game through Discord, Steam chat, a room code or a supported Epic Games installation. A guest can join a passworded room without typing the password. CnCNet uses the active player profile and shows the number of open games on the main menu.

**Epic Private Game** opens a separate game for two players with friend codes and Discord invitations. Links to Epic's terms and privacy policy are under **Options > Online**. The globe shows illustrative Epic regions alongside CnCNet sites.

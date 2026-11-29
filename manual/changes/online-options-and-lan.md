---
title: Complete the online options, make the local network ports editable, and stop network freezes
category: feature
release: 0.2.0
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

The Online page of the options and the lobby's settings window now carry every setting of the CnCNet client's own CnCNet tab:
- skipping the name prompt
- staying connected outside the lobby
- writing the game's folder to the registry (`HKCU\SOFTWARE\TiberianSun`, `InstallPath`)
- detailed Discord status
- game invitations from friends only
- no pop-ups for private messages
- who may send private messages
- which other games' rooms to list

The player's name and the local network's lobby and match ports can be typed in on the Online page; every machine on a network must use the same ports.

In the lobby, clicking a player starts a private message. The chat takes `/msg`, `/friend`, `/unfriend`, `/invite` and `/help`, and friends are marked in the player list. Discord status uses the game's own application ID; `[CnCNet] DiscordAppId` in `SUN.INI` overrides it.

The game now links the system's `ws2_32` rather than `wsock32`. A `wsock32.dll` left in the game folder by an old network patch was being loaded in its place, and it blocked the local network lobby and slowed leaving the CnCNet lobby. The lobby also works through the burst of messages that comes on joining a little at a time, so the screen stays responsive.
